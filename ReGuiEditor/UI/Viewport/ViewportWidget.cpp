#include "ViewportWidget.hpp"

#include <UI/Widgets/BusyTask.hpp>

#include <algorithm>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Editor/Document/Document.hpp>
#include <Editor/Document/Selection.hpp>

#include <UI/Explorer/LayoutTreeModel.hpp>

#include <GameGui/GameGui.hpp>

#include <Render/Renderer.hpp>

#include <Scripting/LuaRuntime.hpp>

#include <QtCore/QMetaObject>
#include <QtCore/QMimeData>
#include <QtCore/QTimer>
#include <QtGui/QCursor>
#include <QtGui/QDragEnterEvent>
#include <QtGui/QDragMoveEvent>
#include <QtGui/QDropEvent>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QResizeEvent>
#include <QtGui/QShowEvent>
#include <QtGui/QWheelEvent>

#include <cmath>

ui::ViewportWidget::ViewportWidget(editor::Document& document, rend::Renderer& renderer, gamegui::GameGui& gameGui, scripting::LuaRuntime& lua, QWidget* parent) :
	QWidget(parent),
	document_(document),
	gameGui_(gameGui),
	lua_(lua),
	surface_(*this, renderer.getResourceManager()),
	gizmo_(document) {

	this->setAttribute(Qt::WA_NativeWindow);
	this->setAttribute(Qt::WA_PaintOnScreen);
	this->setAttribute(Qt::WA_NoSystemBackground);
	this->setAttribute(Qt::WA_OpaquePaintEvent);
	this->setMouseTracking(true);
	this->setAcceptDrops(true);
	this->setFocusPolicy(Qt::ClickFocus);
	this->setMinimumSize(64, 64);

	if (!this->viewportRenderer_.initialize(renderer.getResourceManager()))
		LOG_ERROR(CATEGORY_UI, "The viewport could not create all of its render passes.");

	this->livePreviewTimer_ = new QTimer(this);
	this->livePreviewTimer_->setTimerType(Qt::PreciseTimer);
	this->livePreviewTimer_->setInterval(LIVE_PREVIEW_INTERVAL_MS);
	// Live Preview draws the GUI every frame: nothing decides what changed, so animations, effects and real-time widgets always move.
	QObject::connect(this->livePreviewTimer_, &QTimer::timeout, this, [this]() -> void {
		// A video in the background moves by itself: its pictures are drawn when they arrive, with Live Preview off too.
		if ((this->livePreview_ || this->gameGui_.hasBackgroundFrame()) && this->isVisible() && !this->gameGui_.isBusy() && !this->redrawPending_)
			this->requestRedraw(true);
	});

	this->livePreviewTimer_->start();

	document.onTreeChanged.connect([this]() -> void { this->requestRedraw(true); });
	document.onLoaded.connect([this]() -> void {
		this->needsFit_ = true;
		this->requestRedraw(true);
	});
	document.getSelection().onPropertiesChanged.connect([this]() -> void { this->requestRedraw(true); });
	document.getSelection().onChanged.connect([this]() -> void { this->requestRedraw(false); });
}

QSizeF ui::ViewportWidget::getCanvasSize() const {
	return QSizeF(static_cast<qreal>(this->gameGui_.getRenderTargetWidth()), static_cast<qreal>(this->gameGui_.getRenderTargetHeight()));
}

int ui::ViewportWidget::getSnapStep(Qt::KeyboardModifiers modifiers) const {
	return this->snapToGrid_ && !(modifiers & Qt::ShiftModifier) ? this->snapGridSize_ : 0;
}

void ui::ViewportWidget::renderNow(bool vsync) {
	// A canvas or resolution change on another thread owns the GUI; the frame is drawn when it is done.
	if (!this->isVisible() || this->gameGui_.isBusy())
		return;

	rend::SwapChain* swapChain = this->surface_.acquire();
	if (!swapChain)
		return;

	if (this->needsFit_ && this->width() > 0 && this->height() > 0) {
		this->needsFit_ = false;
		this->fit();
	}

	this->lua_.tick();

	if (this->guiDirty_) {
		this->gameGui_.render();
		this->guiDirty_ = false;
	}

	const rend::Color background(ViewportRenderer::BACKGROUND_COLOR[0], ViewportRenderer::BACKGROUND_COLOR[1], ViewportRenderer::BACKGROUND_COLOR[2], 1.0f);
	if (!swapChain->clearRenderTarget(background))
		return;

	const QSizeF canvasSize = this->getCanvasSize();

	ViewState state;
	state.pan = this->camera_.pan;
	state.zoom = this->camera_.zoom;
	state.dpr = static_cast<float>(this->devicePixelRatioF());
	state.canvasSize = canvasSize;
	state.gameGuiView = this->gameGui_.getRenderShaderResourceView();
	state.gizmoRect = this->gizmo_.getScreenRect(this->camera_, canvasSize);
	if (this->interaction_ == Interaction::Create)
		state.gizmoRect = QRectF(this->camera_.contentToView(this->createStart_), this->camera_.contentToView(this->createEnd_)).normalized();
	state.memberRects = this->gizmo_.getMemberScreenRects(this->camera_, canvasSize);
	state.showGrid = this->showGrid_;
	if (this->snapToGrid_ && this->showSnapGrid_)
		state.snapGrid = this->gizmo_.getSnapGrid(canvasSize, this->snapGridSize_);

	this->viewportRenderer_.render(*swapChain, state);

	if (!swapChain->present(vsync))
		return;

	if (!this->firstFramePresented_) {
		this->firstFramePresented_ = true;
		Q_EMIT this->onFirstFramePresented();
	}
}

void ui::ViewportWidget::requestRedraw(bool guiChanged) {
	this->guiDirty_ = this->guiDirty_ || guiChanged;
	if (this->redrawPending_)
		return;

	this->redrawPending_ = true;
	QMetaObject::invokeMethod(this, [this]() -> void {
		this->redrawPending_ = false;
		this->renderNow(true);
	}, Qt::QueuedConnection);
}

void ui::ViewportWidget::cameraChanged() {
	this->requestRedraw(false);

	const int percent = static_cast<int>(std::lround(this->camera_.zoom * 100.0f));
	if (percent == this->lastZoomPercent_)
		return;

	this->lastZoomPercent_ = percent;
	Q_EMIT this->onZoomChanged(percent);
}

void ui::ViewportWidget::zoomIn() {
	this->fitted_ = false;
	this->camera_.zoomBy(ZOOM_MENU_STEP);
	this->cameraChanged();
}

void ui::ViewportWidget::zoomOut() {
	this->fitted_ = false;
	this->camera_.zoomBy(1.0f / ZOOM_MENU_STEP);
	this->cameraChanged();
}

void ui::ViewportWidget::resetZoom() {
	this->fitted_ = false;
	this->camera_.resetZoom();
	this->cameraChanged();
}

void ui::ViewportWidget::resetPan() {
	this->fitted_ = false;
	this->camera_.resetPan();
	this->cameraChanged();
}

void ui::ViewportWidget::fit() {
	this->camera_.fit(this->getCanvasSize(), QSizeF(this->size()));
	this->fitted_ = true;
	this->cameraChanged();
}

void ui::ViewportWidget::setShowGrid(bool enabled) {
	this->showGrid_ = enabled;
	this->requestRedraw(false);
}

void ui::ViewportWidget::setSnapGridSize(int size) {
	this->snapGridSize_ = std::max(1, size);
	this->requestRedraw(false);
}

void ui::ViewportWidget::setShowSnapGrid(bool enabled) {
	this->showSnapGrid_ = enabled;
	this->requestRedraw(false);
}

void ui::ViewportWidget::setSnapToGrid(bool enabled) {
	this->snapToGrid_ = enabled;
	this->requestRedraw(false);
}

void ui::ViewportWidget::setLivePreview(bool enabled) {
	this->livePreview_ = enabled;
	this->requestRedraw(true);
}

void ui::ViewportWidget::runGameGuiTask(const QString& message, std::function<bool()> work, std::function<void(bool)> done) {
	this->gameGui_.setBusy(true);

	runBusy(this->window(), message, [this, work = std::move(work)](const BusyReporter& report) -> bool {
		// Resource names show in the dialog while they load.
		this->gameGui_.setStatusSink([report](std::string_view text) -> void {
			report(QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size())));
		});

		const bool succeeded = work();
		this->gameGui_.setStatusSink({});
		return succeeded;
	}, [this, done = std::move(done)](bool succeeded) -> void {
		this->gameGui_.setBusy(false);
		done(succeeded);

		this->requestRedraw(true);
	});
}

void ui::ViewportWidget::setCanvasSize(int width, int height) {
	if (this->gameGui_.isBusy())
		return;

	const bool matchResolution = this->matchResolution_;
	this->runGameGuiTask("Resizing the canvas", [this, width, height, matchResolution]() -> bool {
		return this->gameGui_.setCanvasSize(static_cast<uint32_t>(width), static_cast<uint32_t>(height), matchResolution);
	}, [this, width, height](bool succeeded) -> void {
		if (!succeeded)
			return;

		Q_EMIT this->canvasSizeChanged(width, height);
		Q_EMIT this->resolutionChanged(static_cast<int>(this->gameGui_.getResolutionWidth()), static_cast<int>(this->gameGui_.getResolutionHeight()));
		this->fit();
	});
}

void ui::ViewportWidget::setMatchResolution(bool enabled) {
	this->matchResolution_ = enabled;
	if (enabled)
		this->setCanvasSize(static_cast<int>(this->gameGui_.getRenderTargetWidth()), static_cast<int>(this->gameGui_.getRenderTargetHeight()));
}

void ui::ViewportWidget::setResolution(int width, int height) {
	if (this->gameGui_.isBusy())
		return;

	this->matchResolution_ = false;

	this->runGameGuiTask("Loading the MyGUI resolution", [this, width, height]() -> bool {
		return this->gameGui_.setResolution(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
	}, [this](bool) -> void {
		Q_EMIT this->resolutionChanged(static_cast<int>(this->gameGui_.getResolutionWidth()), static_cast<int>(this->gameGui_.getResolutionHeight()));
	});
}

bool ui::ViewportWidget::isLivePreview() const {
	return this->livePreview_;
}

void ui::ViewportWidget::paintEvent(QPaintEvent*) {
	this->renderNow(true);
}

void ui::ViewportWidget::resizeEvent(QResizeEvent* event) {
	QWidget::resizeEvent(event);

	if (this->fitted_ && !this->needsFit_)
		this->fit();

	// Redraw right away, without waiting for vsync, so the content follows the window edge while it is dragged.
	this->renderNow(false);
	this->requestRedraw(false);
}

void ui::ViewportWidget::showEvent(QShowEvent* event) {
	QWidget::showEvent(event);

	this->requestRedraw(true);

	this->lastZoomPercent_ = static_cast<int>(std::lround(this->camera_.zoom * 100.0f));
	Q_EMIT this->onZoomChanged(this->lastZoomPercent_);
}

bool ui::ViewportWidget::event(QEvent* event) {
	switch (event->type()) {
	case QEvent::WinIdChange:
		// The old window is gone, and the swap chain belonged to it.
		this->surface_.release();
		this->requestRedraw(false);
		break;
	case QEvent::DevicePixelRatioChange:
		this->requestRedraw(false);
		break;
	default:
		break;
	}

	return QWidget::event(event);
}

void ui::ViewportWidget::wheelEvent(QWheelEvent* event) {
	const float notches = static_cast<float>(event->angleDelta().y()) / 120.0f;
	if (notches == 0.0f) {
		event->ignore();
		return;
	}

	this->fitted_ = false;
	this->camera_.zoomAt(1.0f + notches * ZOOM_WHEEL_SENSITIVITY, event->position());
	this->cameraChanged();
	event->accept();
}

void ui::ViewportWidget::updateCursor(const QPointF& position) {
	if (!this->createType_.empty()) {
		this->setCursor(Qt::CrossCursor);
		return;
	}

	const std::optional<Qt::CursorShape> shape = this->gizmo_.getCursor(this->camera_, this->getCanvasSize(), position);
	if (shape)
		this->setCursor(*shape);
	else
		this->unsetCursor();
}

void ui::ViewportWidget::pickWidget(const QPointF& position, bool addToSelection) {
	const QPointF content = this->camera_.viewToContent(position);
	const float x = static_cast<float>(content.x());
	const float y = static_cast<float>(content.y());

	if (addToSelection)
		(void)this->document_.getSelection().toggleAt(x, y);
	else
		(void)this->document_.getSelection().selectAt(x, y);
}

void ui::ViewportWidget::setCreateTool(const std::string& type) {
	this->createType_ = type;
	this->updateCursor(this->mapFromGlobal(QCursor::pos()));
}

void ui::ViewportWidget::placeSelection(const QRectF& area, bool withSize) {
	// The new widget was just selected; its bounds and its parent's come with the next read.
	this->document_.refreshNow();

	// The root interface has no bounds of its own: it is the whole canvas, so a widget in it counts from the top left corner.
	const editor::Selection& selection = this->document_.getSelection();
	const double parentX = selection.getParentBounds() ? selection.getParentBounds()->x : 0.0;
	const double parentY = selection.getParentBounds() ? selection.getParentBounds()->y : 0.0;

	// Canvas pixels to layout units, which is what the properties hold.
	const double scale = this->getCanvasSize().height() / LAYOUT_VIEW_HEIGHT;

	editor::PropertyValue position;
	position.hasValue = true;
	position.numbers = { 0.0, std::round((area.left() - parentX) / scale), 0.0, std::round((area.top() - parentY) / scale) };
	(void)this->document_.getSelection().setPropertyValue("position", position);

	if (!withSize)
		return;

	editor::PropertyValue size;
	size.hasValue = true;
	size.numbers = { 0.0, std::max(1.0, std::round(area.width() / scale)), 0.0, std::max(1.0, std::round(area.height() / scale)) };
	if (!this->document_.getSelection().setPropertyValue("size", size))
		LOG_WARNING(CATEGORY_UI, "The new widget could not be sized.");
}

// The widget goes into the one under the start of the drag (or its parent, if that takes no children).
void ui::ViewportWidget::finishCreate(const QPointF& position) {
	const std::string type = this->createType_;
	this->createType_.clear();
	Q_EMIT this->onCreateToolFinished();

	if (!this->document_.getLayoutTree())
		return;

	const QPointF travel = position - this->pressPosition_;
	const bool isClick = travel.x() * travel.x() + travel.y() * travel.y() <= CLICK_SLOP * CLICK_SLOP;
	const QRectF area = QRectF(this->createStart_, this->createEnd_).normalized();

	const std::optional<base::Uuid> hit = this->document_.getWidgetUnderMouse(static_cast<float>(this->createStart_.x()), static_cast<float>(this->createStart_.y()));
	const std::optional<base::Uuid> parentId = hit ? this->document_.getContainerFor(*hit) : std::optional<base::Uuid>(this->document_.getLayoutTree()->uniqueId);
	if (parentId && this->document_.createWidget(*parentId, type))
		this->placeSelection(area, !isClick);
}

void ui::ViewportWidget::beginPress(const QPointF& position, Qt::KeyboardModifiers modifiers) {
	this->pressPosition_ = position;
	this->lastPosition_ = position;

	if (!this->createType_.empty() && this->document_.hasLayout()) {
		this->createStart_ = this->camera_.viewToContent(position);
		this->createEnd_ = this->createStart_;
		this->interaction_ = Interaction::Create;
		this->isPickCandidate_ = false;
		this->requestRedraw(false);
		return;
	}

	this->isAddingToSelection_ = (modifiers & (Qt::ControlModifier | Qt::ShiftModifier)) != 0;

	if (this->gizmo_.press(this->camera_, this->getCanvasSize(), position, !this->isAddingToSelection_)) {
		this->interaction_ = Interaction::Gizmo;
		this->isPickCandidate_ = false;
	} else {
		this->interaction_ = Interaction::Pan;
		this->isPickCandidate_ = true;
	}

	this->updateCursor(position);
	this->requestRedraw(false);
}

void ui::ViewportWidget::mousePressEvent(QMouseEvent* event) {
	if (event->button() == Qt::MiddleButton) {
		this->setFocus(Qt::MouseFocusReason);
		this->pressPosition_ = event->position();
		this->lastPosition_ = event->position();
		this->interaction_ = Interaction::Pan;
		this->isPickCandidate_ = false;
		return;
	}

	if (event->button() != Qt::LeftButton) {
		QWidget::mousePressEvent(event);
		return;
	}

	this->setFocus(Qt::MouseFocusReason);
	this->beginPress(event->position(), event->modifiers());
}

void ui::ViewportWidget::mouseDoubleClickEvent(QMouseEvent* event) {
	if (event->button() != Qt::LeftButton) {
		QWidget::mouseDoubleClickEvent(event);
		return;
	}

	this->beginPress(event->position(), event->modifiers());

	// A drag that grabbed the selected widget does not fit the view.
	if (this->interaction_ == Interaction::Pan)
		this->fit();
}

void ui::ViewportWidget::mouseMoveEvent(QMouseEvent* event) {
	const QPointF position = event->position();

	switch (this->interaction_) {
	case Interaction::Gizmo:
		this->gizmo_.move(this->camera_, this->getCanvasSize(), this->getSnapStep(event->modifiers()), position);
		this->requestRedraw(false);
		break;
	case Interaction::Pan: {
		const QPointF delta = position - this->lastPosition_;
		if (!delta.isNull()) {
			this->fitted_ = false;
			this->camera_.panBy(delta);
			this->cameraChanged();
		}

		break;
	}
	case Interaction::Create:
		this->createEnd_ = this->camera_.viewToContent(position);
		this->requestRedraw(false);
		break;
	case Interaction::None:
		break;
	}

	this->lastPosition_ = position;
	this->updateCursor(position);
}

void ui::ViewportWidget::mouseReleaseEvent(QMouseEvent* event) {
	if (event->button() != Qt::LeftButton && event->button() != Qt::MiddleButton) {
		QWidget::mouseReleaseEvent(event);
		return;
	}

	const QPointF position = event->position();
	const Interaction interaction = this->interaction_;
	this->interaction_ = Interaction::None;

	if (event->button() == Qt::MiddleButton) {
		this->updateCursor(position);
		return;
	}

	if (interaction == Interaction::Create) {
		this->createEnd_ = this->camera_.viewToContent(position);
		this->finishCreate(position);
	} else if (interaction == Interaction::Gizmo) {
		if (this->gizmo_.release(this->camera_, this->getCanvasSize(), this->getSnapStep(event->modifiers()), position))
			this->pickWidget(position, this->isAddingToSelection_);
	} else if (interaction == Interaction::Pan && this->isPickCandidate_) {
		const QPointF travel = position - this->pressPosition_;
		if (travel.x() * travel.x() + travel.y() * travel.y() <= CLICK_SLOP * CLICK_SLOP)
			this->pickWidget(position, this->isAddingToSelection_);
	}

	this->isPickCandidate_ = false;
	this->updateCursor(position);
	this->requestRedraw(false);
}

void ui::ViewportWidget::dragEnterEvent(QDragEnterEvent* event) {
	if (event->mimeData()->hasFormat(LayoutTreeModel::TYPE_MIME_TYPE) && this->document_.hasLayout())
		event->acceptProposedAction();
}

void ui::ViewportWidget::dragMoveEvent(QDragMoveEvent* event) {
	event->acceptProposedAction();
}

// A widget type dropped on the canvas becomes a child of the widget under the drop (or of its parent when that one takes no children), at the place of the drop.
void ui::ViewportWidget::dropEvent(QDropEvent* event) {
	const QMimeData* data = event->mimeData();
	if (!data->hasFormat(LayoutTreeModel::TYPE_MIME_TYPE) || !this->document_.getLayoutTree())
		return;

	const QPointF content = this->camera_.viewToContent(event->position());
	const std::optional<base::Uuid> hit = this->document_.getWidgetUnderMouse(static_cast<float>(content.x()), static_cast<float>(content.y()));
	const std::optional<base::Uuid> parentId = hit ? this->document_.getContainerFor(*hit) : std::optional<base::Uuid>(this->document_.getLayoutTree()->uniqueId);
	if (!parentId)
		return;

	event->acceptProposedAction();
	if (this->document_.createWidget(*parentId, data->data(LayoutTreeModel::TYPE_MIME_TYPE).toStdString()))
		this->placeSelection(QRectF(content, QSizeF(0.0, 0.0)), false);
}

void ui::ViewportWidget::keyPressEvent(QKeyEvent* event) {
	if (event->key() == Qt::Key_Escape && !this->createType_.empty()) {
		this->createType_.clear();
		this->interaction_ = Interaction::None;
		this->updateCursor(this->mapFromGlobal(QCursor::pos()));
		this->requestRedraw(false);
		Q_EMIT this->onCreateToolFinished();
		event->accept();
		return;
	}

	if (event->key() == Qt::Key_Escape && this->gizmo_.cancel()) {
		// The button is still down: the rest of the drag pans, as nothing else is grabbed.
		this->interaction_ = Interaction::Pan;
		this->isPickCandidate_ = false;

		this->updateCursor(this->mapFromGlobal(QCursor::pos()));
		this->requestRedraw(false);
		event->accept();
		return;
	}

	if (this->gizmo_.nudge(this->getCanvasSize(), event->key(), event->modifiers(), this->snapGridSize_)) {
		this->requestRedraw(false);
		event->accept();
		return;
	}

	QWidget::keyPressEvent(event);
}
