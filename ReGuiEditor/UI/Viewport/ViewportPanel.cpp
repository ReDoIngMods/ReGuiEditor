#include "ViewportPanel.hpp"

#include "CanvasPresets.hpp"
#include "ViewportWidget.hpp"

#include <Editor/Commands/Command.hpp>
#include <Editor/Commands/CommandRegistry.hpp>

#include <GameGui/GameGui.hpp>

#include <Platform/Audio/AudioEngine.hpp>

#include <UI/Test/TestWindow.hpp>
#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Workbench/Menus.hpp>

#include <QtCore/QRegularExpression>
#include <QtCore/QSignalBlocker>
#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtGui/QAction>
#include <QtGui/QPalette>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

std::optional<QSize> ui::ViewportPanel::parseCanvasSize(const QString& text) {
	static const QRegularExpression pattern(R"(^\s*(\d+)\s*[xX*\x{00D7}]\s*(\d+)\s*$)");
	const QRegularExpressionMatch match = pattern.match(text);
	if (!match.hasMatch())
		return std::nullopt;

	const int width = match.captured(1).toInt();
	const int height = match.captured(2).toInt();
	if (width < MIN_CANVAS_SIDE || width > MAX_CANVAS_SIDE || height < MIN_CANVAS_SIDE || height > MAX_CANVAS_SIDE)
		return std::nullopt;

	return QSize(width, height);
}

ui::ViewportPanel::ViewportPanel(editor::Document& document, editor::CommandRegistry& commands, Menus& menus, IconCache& icons, rend::Renderer& renderer, gamegui::GameGui& gameGui, scripting::LuaRuntime& lua, QWidget* parent) :
	QWidget(parent),
	commands_(commands),
	icons_(icons),
	renderer_(renderer),
	gameGui_(gameGui) {

	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	this->viewport_ = new ViewportWidget(document, renderer, gameGui, lua, this);

	this->registerCommands();

	QWidget* toolbar = new QWidget(this);
	toolbar->setObjectName("ViewportToolbar");
	toolbar->setAttribute(Qt::WA_StyledBackground, true);

	QHBoxLayout* bar = new QHBoxLayout(toolbar);
	bar->setContentsMargins(SPACE_2, SPACE_1, SPACE_2, SPACE_1);
	bar->setSpacing(SPACE_1);

	const QColor tint = this->palette().color(QPalette::ButtonText);
	const auto iconOf = [&](const char* name) -> QIcon {
		return icons.icon(std::string("$RGE_DATA/Icons/") + name + ".svg", TOOLBAR_ICON_SIZE, tint);
	};

	const auto addButton = [&](QAction* action) -> void {
		QToolButton* button = new QToolButton(toolbar);
		button->setDefaultAction(action);
		button->setToolButtonStyle(Qt::ToolButtonIconOnly);
		button->setIconSize(QSize(TOOLBAR_ICON_SIZE, TOOLBAR_ICON_SIZE));
		fixSize(button, CONTROL_HEIGHT, CONTROL_HEIGHT);
		bar->addWidget(button);
	};

	const auto addCommand = [&](std::string_view id, const char* iconName, const QString& toolTip) -> void {
		QAction* action = menus.actionFor(id);
		if (!action)
			return;

		action->setIcon(iconOf(iconName));
		action->setToolTip(toolTip);
		addButton(action);
	};

	const auto addSeparator = [&]() -> void {
		QFrame* separator = new QFrame(toolbar);
		separator->setObjectName("ToolbarSeparator");
		fixSize(separator, 1, CONTROL_HEIGHT - SPACE_2);
		bar->addSpacing(SPACE_1);
		bar->addWidget(separator);
		bar->addSpacing(SPACE_1);
	};

	addCommand("view.zoomOut", "minus", "Zoom out");

	QToolButton* zoomLabel = new QToolButton(toolbar);
	zoomLabel->setText("100%");
	zoomLabel->setToolTip("Reset zoom");
	zoomLabel->setAutoRaise(true);
	fixSize(zoomLabel, ZOOM_LABEL_WIDTH, CONTROL_HEIGHT);
	QObject::connect(zoomLabel, &QToolButton::clicked, this->viewport_, &ViewportWidget::resetZoom);
	bar->addWidget(zoomLabel);

	addCommand("view.zoomIn", "plus", "Zoom in");

	addSeparator();

	QAction* fitAction = new QAction(iconOf("fit"), "Fit", toolbar);
	fitAction->setToolTip("Fit to view");
	QObject::connect(fitAction, &QAction::triggered, this->viewport_, &ViewportWidget::fit);
	addButton(fitAction);

	addCommand("view.showGrid", "grid", "Toggle grid");
	addCommand("view.snapToGrid", "snap", "Snap to grid (hold Shift to skip)");
	addCommand("view.showSnapGrid", "snap-grid", "Show the snap grid while snapping");

	addSeparator();

	addCommand("view.testMode", "play", "Test Mode: work the GUI like in the game, in a window of its own");

	bar->addStretch(1);

	QLabel* canvasLabel = new QLabel("Canvas", toolbar);
	canvasLabel->setObjectName("ToolbarLabel");
	bar->addWidget(canvasLabel);

	QComboBox* canvasSize = new QComboBox(toolbar);
	canvasSize->setObjectName("CanvasSize");
	canvasSize->setEditable(true);
	canvasSize->setInsertPolicy(QComboBox::NoInsert);
	canvasSize->setToolTip("Size of the game GUI's canvas. Pick one or type e.g. 1600 x 900.");
	fixSize(canvasSize, CANVAS_COMBO_WIDTH, CONTROL_HEIGHT);
	for (const CanvasPreset& preset : CANVAS_PRESETS)
		canvasSize->addItem(formatCanvasSize(preset.width, preset.height), QSize(preset.width, preset.height));

	bar->addWidget(canvasSize);

	QLabel* resolutionLabel = new QLabel("MyGUI", toolbar);
	resolutionLabel->setObjectName("ToolbarLabel");
	bar->addWidget(resolutionLabel);

	QComboBox* resolution = new QComboBox(toolbar);
	resolution->setObjectName("UiResolution");
	resolution->setToolTip("MyGUI resolution: the skin and font set the game GUI uses. Turns Auto off.");
	fixSize(resolution, CANVAS_COMBO_WIDTH, CONTROL_HEIGHT);
	for (const auto& [width, height] : gameGui.getResolutions())
		resolution->addItem(formatCanvasSize(static_cast<int>(width), static_cast<int>(height)), QSize(static_cast<int>(width), static_cast<int>(height)));

	bar->addWidget(resolution);

	QAction* autoAction = menus.actionFor("view.matchResolution");

	QCheckBox* autoResolution = new QCheckBox("Auto", toolbar);
	autoResolution->setObjectName("AutoResolution");
	autoResolution->setToolTip("Pick the MyGUI resolution (skins and fonts) that fits the canvas size whenever it changes");
	autoResolution->setChecked(autoAction && autoAction->isChecked());
	bar->addWidget(autoResolution);

	// The command owns the state; the box shows it and asks the command to change it.
	QObject::connect(autoResolution, &QCheckBox::clicked, autoAction, &QAction::trigger);
	QObject::connect(autoAction, &QAction::toggled, autoResolution, [autoResolution](bool checked) -> void {
		const QSignalBlocker blocker(autoResolution);
		autoResolution->setChecked(checked);
	});

	layout->addWidget(toolbar);
	layout->addWidget(this->viewport_, 1);

	const auto showSize = [canvasSize](int width, int height) -> void {
		canvasSize->setCurrentText(formatCanvasSize(width, height));
	};
	showSize(static_cast<int>(gameGui.getRenderTargetWidth()), static_cast<int>(gameGui.getRenderTargetHeight()));

	// Picking a preset or pressing Enter in the box; text that is not a size goes back to the current one.
	ViewportWidget* viewport = this->viewport_;
	const auto applyText = [viewport, &gameGui, showSize](const QString& text) -> void {
		const std::optional<QSize> size = parseCanvasSize(text);
		if (size)
			viewport->setCanvasSize(size->width(), size->height());
		else
			showSize(static_cast<int>(gameGui.getRenderTargetWidth()), static_cast<int>(gameGui.getRenderTargetHeight()));
	};
	QObject::connect(canvasSize, &QComboBox::textActivated, this, applyText);
	// With NoInsert the combo box does not report Enter itself.
	QObject::connect(canvasSize->lineEdit(), &QLineEdit::returnPressed, this, [canvasSize, applyText]() -> void {
		applyText(canvasSize->currentText());
	});
	QObject::connect(this->viewport_, &ViewportWidget::canvasSizeChanged, this, [showSize](int width, int height) -> void {
		showSize(width, height);
	});
	QObject::connect(this->viewport_, &ViewportWidget::canvasSizeChanged, this, &ViewportPanel::canvasSizeChanged);

	// Show the resolution in use, and take over from Match Resolution when the user picks one.
	const auto showResolution = [resolution](int width, int height) -> void {
		const int index = resolution->findData(QSize(width, height));
		if (index >= 0) {
			const QSignalBlocker blocker(resolution);
			resolution->setCurrentIndex(index);
		}
	};
	showResolution(static_cast<int>(gameGui.getResolutionWidth()), static_cast<int>(gameGui.getResolutionHeight()));

	QObject::connect(resolution, &QComboBox::activated, this, [viewport, resolution, this](int index) -> void {
		const QSize size = resolution->itemData(index).toSize();
		viewport->setResolution(size.width(), size.height());
		this->commands_.onStateChanged.emit();
	});
	QObject::connect(this->viewport_, &ViewportWidget::resolutionChanged, this, [showResolution](int width, int height) -> void {
		showResolution(width, height);
	});

	QObject::connect(this->viewport_, &ViewportWidget::onFirstFramePresented, this, &ViewportPanel::onFirstFramePresented);
	QObject::connect(this->viewport_, &ViewportWidget::onZoomChanged, this, &ViewportPanel::onZoomChanged);
	QObject::connect(this->viewport_, &ViewportWidget::onZoomChanged, zoomLabel, [zoomLabel](int percent) -> void {
		zoomLabel->setText(QString("%1%").arg(percent));
	});
}

void ui::ViewportPanel::setSnapGridSize(int size) {
	this->viewport_->setSnapGridSize(size);
}

void ui::ViewportPanel::toggleTestMode() {
	if (!this->testWindow_) {
		this->testWindow_ = new TestWindow(this->window(), this->icons_, this->renderer_, this->gameGui_);
		QObject::connect(this->testWindow_, &TestWindow::onVisibilityChanged, this, [this](bool visible) -> void {
			this->gameGui_.getAudio().setActive(visible);
			this->commands_.onStateChanged.emit();
		});
	}

	if (this->testWindow_->isVisible())
		this->testWindow_->hide();
	else
		this->testWindow_->open();
}

void ui::ViewportPanel::registerCommands() {
	ViewportWidget* viewport = this->viewport_;
	editor::CommandRegistry& commands = this->commands_;

	commands.add({ "view.zoomIn", "Zoom In", { "Ctrl++" }, {}, {}, [viewport]() -> void { viewport->zoomIn(); } });
	commands.add({ "view.zoomOut", "Zoom Out", { "Ctrl+-" }, {}, {}, [viewport]() -> void { viewport->zoomOut(); } });
	commands.add({ "view.fit", "Fit to View", { "Ctrl+9" }, {}, {}, [viewport]() -> void { viewport->fit(); } });
	commands.add({ "view.resetZoom", "Reset Zoom", { "Ctrl+0" }, {}, {}, [viewport]() -> void { viewport->resetZoom(); } });
	commands.add({ "view.resetPan", "Reset Pan", {}, {}, {}, [viewport]() -> void { viewport->resetPan(); } });

	commands.add({ "view.showGrid", "Show Background Grid", { "Ctrl+G" }, {},
		[viewport]() -> bool { return viewport->isShowingGrid(); },
		[viewport, &commands]() -> void {
			viewport->setShowGrid(!viewport->isShowingGrid());
			commands.onStateChanged.emit();
		} });

	commands.add({ "view.showSnapGrid", "Show Snap Grid", {}, {},
		[viewport]() -> bool { return viewport->isShowingSnapGrid(); },
		[viewport, &commands]() -> void {
			viewport->setShowSnapGrid(!viewport->isShowingSnapGrid());
			commands.onStateChanged.emit();
		} });

	commands.add({ "view.snapToGrid", "Snap to Grid", { "Ctrl+Shift+G" }, {},
		[viewport]() -> bool { return viewport->isSnappingToGrid(); },
		[viewport, &commands]() -> void {
			viewport->setSnapToGrid(!viewport->isSnappingToGrid());
			commands.onStateChanged.emit();
		} });

	commands.add({ "view.matchResolution", "Auto MyGUI Resolution", {}, {},
		[viewport]() -> bool { return viewport->isMatchingResolution(); },
		[viewport, &commands]() -> void {
			viewport->setMatchResolution(!viewport->isMatchingResolution());
			commands.onStateChanged.emit();
		} });

	commands.add({ "view.testMode", "Test Mode", { "F5" }, {},
		[this]() -> bool { return this->testWindow_ && this->testWindow_->isVisible(); },
		[this]() -> void { this->toggleTestMode(); } });

	commands.add({ "view.livePreview", "Live Preview", { "Ctrl+L" }, {},
		[viewport]() -> bool { return viewport->isLivePreview(); },
		[viewport, &commands]() -> void {
			viewport->setLivePreview(!viewport->isLivePreview());
			commands.onStateChanged.emit();
		} });
}
