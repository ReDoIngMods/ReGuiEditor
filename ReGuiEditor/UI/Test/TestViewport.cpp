#include "TestViewport.hpp"

#include <GameGui/GameGui.hpp>

#include <Render/Renderer.hpp>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <QtCore/QTimer>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QWheelEvent>

#include <cmath>

// The scan codes the GUI knows the extended keys by; the others come from the keyboard (Windows numbers them the same way).
constexpr int SCAN_INSERT = 0xD2;
constexpr int SCAN_DELETE = 0xD3;
constexpr int SCAN_HOME = 0xC7;
constexpr int SCAN_END = 0xCF;
constexpr int SCAN_PAGE_UP = 0xC9;
constexpr int SCAN_PAGE_DOWN = 0xD1;
constexpr int SCAN_LEFT = 0xCB;
constexpr int SCAN_RIGHT = 0xCD;
constexpr int SCAN_UP = 0xC8;
constexpr int SCAN_DOWN = 0xD0;

constexpr uint32_t FIRST_PRINTABLE = 0x20;
constexpr uint32_t DELETE_CHARACTER = 0x7F;

ui::TestViewport::TestViewport(rend::Renderer& renderer, gamegui::GameGui& gameGui, QWidget* parent) :
	QWidget(parent),
	gameGui_(gameGui),
	surface_(*this, renderer.getResourceManager()) {

	this->setAttribute(Qt::WA_NativeWindow);
	this->setAttribute(Qt::WA_PaintOnScreen);
	this->setAttribute(Qt::WA_NoSystemBackground);
	this->setAttribute(Qt::WA_OpaquePaintEvent);
	this->setMouseTracking(true);
	this->setFocusPolicy(Qt::StrongFocus);
	this->setMinimumSize(160, 90);

	if (!this->viewportRenderer_.initialize(renderer.getResourceManager()))
		LOG_ERROR(CATEGORY_UI, "The test view could not create all of its render passes.");

	this->frameTimer_ = new QTimer(this);
	this->frameTimer_->setTimerType(Qt::PreciseTimer);
	this->frameTimer_->setInterval(FRAME_INTERVAL_MS);
	QObject::connect(this->frameTimer_, &QTimer::timeout, this, &TestViewport::renderNow);
}

QPoint ui::TestViewport::toCanvas(const QPointF& position) const {
	const QPointF content = this->camera_.viewToContent(position);
	return QPoint(static_cast<int>(std::floor(content.x())), static_cast<int>(std::floor(content.y())));
}

int ui::TestViewport::toScanCode(const QKeyEvent& event) {
	switch (event.key()) {
	case Qt::Key_Insert: return SCAN_INSERT;
	case Qt::Key_Delete: return SCAN_DELETE;
	case Qt::Key_Home: return SCAN_HOME;
	case Qt::Key_End: return SCAN_END;
	case Qt::Key_PageUp: return SCAN_PAGE_UP;
	case Qt::Key_PageDown: return SCAN_PAGE_DOWN;
	case Qt::Key_Left: return SCAN_LEFT;
	case Qt::Key_Right: return SCAN_RIGHT;
	case Qt::Key_Up: return SCAN_UP;
	case Qt::Key_Down: return SCAN_DOWN;
	default: return static_cast<int>(event.nativeScanCode() & 0xFF);
	}
}

void ui::TestViewport::renderNow() {
	if (!this->isVisible() || this->gameGui_.isBusy())
		return;

	rend::SwapChain* swapChain = this->surface_.acquire();
	if (!swapChain)
		return;

	this->camera_.fit(QSizeF(static_cast<qreal>(this->gameGui_.getRenderTargetWidth()), static_cast<qreal>(this->gameGui_.getRenderTargetHeight())), QSizeF(this->size()));
	this->gameGui_.render();

	const rend::Color background(ViewportRenderer::BACKGROUND_COLOR[0], ViewportRenderer::BACKGROUND_COLOR[1], ViewportRenderer::BACKGROUND_COLOR[2], 1.0f);
	if (!swapChain->clearRenderTarget(background))
		return;

	ViewState state;
	state.pan = this->camera_.pan;
	state.zoom = this->camera_.zoom;
	state.dpr = static_cast<float>(this->devicePixelRatioF());
	state.canvasSize = QSizeF(static_cast<qreal>(this->gameGui_.getRenderTargetWidth()), static_cast<qreal>(this->gameGui_.getRenderTargetHeight()));
	state.gameGuiView = this->gameGui_.getRenderShaderResourceView();
	state.showGrid = false;

	this->viewportRenderer_.render(*swapChain, state);
	(void)swapChain->present(true);
}

void ui::TestViewport::injectMouse(const QMouseEvent& event, bool pressed, bool released) {
	const QPoint point = this->toCanvas(event.position());

	this->gameGui_.injectModifiers((event.modifiers() & Qt::ShiftModifier) != 0, (event.modifiers() & Qt::ControlModifier) != 0);
	this->gameGui_.injectMouseMove(point.x(), point.y());

	if (!pressed && !released)
		return;

	gamegui::PointerButton button = gamegui::PointerButton::Left;
	if (event.button() == Qt::RightButton)
		button = gamegui::PointerButton::Right;
	else if (event.button() == Qt::MiddleButton)
		button = gamegui::PointerButton::Middle;

	this->gameGui_.injectMouseButton(point.x(), point.y(), button, pressed);
}

void ui::TestViewport::paintEvent(QPaintEvent*) {
	this->renderNow();
}

void ui::TestViewport::showEvent(QShowEvent* event) {
	QWidget::showEvent(event);
	this->frameTimer_->start();
}

void ui::TestViewport::hideEvent(QHideEvent* event) {
	QWidget::hideEvent(event);

	this->frameTimer_->stop();
	this->gameGui_.injectModifiers(false, false);
	this->gameGui_.injectMouseMove(OUTSIDE, OUTSIDE);
}

bool ui::TestViewport::event(QEvent* event) {
	// The old native window is gone, and the swap chain belonged to it.
	if (event->type() == QEvent::WinIdChange)
		this->surface_.release();

	return QWidget::event(event);
}

// Tab is a key of the GUI here, not a move between controls.
bool ui::TestViewport::focusNextPrevChild(bool) {
	return false;
}

void ui::TestViewport::leaveEvent(QEvent* event) {
	QWidget::leaveEvent(event);
	this->gameGui_.injectMouseMove(OUTSIDE, OUTSIDE);
}

void ui::TestViewport::focusOutEvent(QFocusEvent* event) {
	QWidget::focusOutEvent(event);
	this->gameGui_.injectModifiers(false, false);
}

void ui::TestViewport::mousePressEvent(QMouseEvent* event) {
	this->setFocus(Qt::MouseFocusReason);
	this->injectMouse(*event, true, false);
}

void ui::TestViewport::mouseMoveEvent(QMouseEvent* event) {
	this->injectMouse(*event, false, false);
}

void ui::TestViewport::mouseReleaseEvent(QMouseEvent* event) {
	this->injectMouse(*event, false, true);
}

void ui::TestViewport::wheelEvent(QWheelEvent* event) {
	const QPoint point = this->toCanvas(event->position());
	this->gameGui_.injectMouseWheel(point.x(), point.y(), event->angleDelta().y());
	event->accept();
}

void ui::TestViewport::keyPressEvent(QKeyEvent* event) {
	this->gameGui_.injectModifiers((event->modifiers() & Qt::ShiftModifier) != 0, (event->modifiers() & Qt::ControlModifier) != 0);

	if (event->key() == Qt::Key_Shift || event->key() == Qt::Key_Control)
		return;

	uint32_t character = 0;
	const QString text = event->text();
	if (!text.isEmpty()) {
		const uint32_t code = text.toUcs4().front();
		if (code >= FIRST_PRINTABLE && code != DELETE_CHARACTER)
			character = code;
	}

	this->gameGui_.injectKeyPress(toScanCode(*event), character);
}

void ui::TestViewport::keyReleaseEvent(QKeyEvent* event) {
	this->gameGui_.injectModifiers((event->modifiers() & Qt::ShiftModifier) != 0, (event->modifiers() & Qt::ControlModifier) != 0);

	if (!event->isAutoRepeat())
		this->gameGui_.injectKeyRelease(toScanCode(*event));
}
