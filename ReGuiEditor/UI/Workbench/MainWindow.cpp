#include "MainWindow.hpp"

#include <UI/Widgets/ResourcePickerDialog.hpp>

#include "InputRecorder.hpp"
#include "OutputPanel.hpp"
#include "ProcessStats.hpp"
#include "StyleSheets.hpp"
#include "Theme.hpp"
#include "Toasts.hpp"

#include <UI/Explorer/ExplorerPanel.hpp>
#include <UI/FilePicker/FilePickerDialog.hpp>
#include <UI/Properties/PropertiesPanel.hpp>
#include <UI/StartScreen/StartScreenDialog.hpp>
#include <UI/Video/VideoConverterDialog.hpp>
#include <UI/Toolbox/ToolboxPanel.hpp>
#include <UI/Viewport/ViewportPanel.hpp>
#include <UI/Viewport/ViewportWidget.hpp>
#include <UI/Widgets/ConfirmDialog.hpp>
#include <UI/Widgets/DockTitleBar.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Widgets/TitleBar.hpp>
#include <UI/Widgets/WindowResizer.hpp>

#include <Base/Automation/Automation.hpp>
#include <Base/HotReload/HotReloadManager.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Text/PathFormatter.hpp> // VCIC-Excluded

#include <Editor/Commands/Command.hpp>
#include <Editor/Commands/CommandRegistry.hpp>
#include <Editor/Content/ContentBrowser.hpp>
#include <Editor/Document/Document.hpp>
#include <Editor/Files/LayoutFiles.hpp>
#include <Editor/Files/LayoutPreviews.hpp>

#include <GameGui/Background/BackgroundImageHelper.hpp>
#include <GameGui/GameGui.hpp>
#include <GameGui/Resources/ResourcePreview.hpp>

#include <Platform/Config/Config.hpp>
#include <Platform/Steam/UgcCatalog.hpp>
#include <Platform/Steam/UgcMod.hpp>

#include <Render/Renderer.hpp>

#include <Scripting/LuaRuntime.hpp>

#include <QtCore/QBuffer>
#include <QtCore/QByteArray>
#include <QtCore/QFileInfo>
#include <QtCore/QString>
#include <QtGui/QAction>
#include <QtGui/QCloseEvent>
#include <QtGui/QColor>
#include <QtGui/QCursor>
#include <QtGui/QFontMetrics>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtGui/QPalette>
#include <QtGui/QScreen>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QStyle>

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

QRect ui::MainWindow::launchGeometry() {
	const QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
	if (!screen)
		screen = QGuiApplication::primaryScreen();

	const QRect available = screen->availableGeometry();

	const double height = std::min(available.height() * LAUNCH_SCREEN_FRACTION, available.width() * LAUNCH_SCREEN_FRACTION * 9.0 / 16.0);
	const QSize size(static_cast<int>(height * 16.0 / 9.0) & ~1, static_cast<int>(height) & ~1);

	return QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, size, available);
}

ui::MainWindow::MainWindow(const MainWindowDeps& deps) :
	deps_(deps),
	files_(deps.document),
	recentFiles_(deps.config),
	icons_(deps.fileSystem),
	thumbnails_(deps.fileSystem, deps.hotReload, this),
	fileIcons_(deps.fileSystem, this->icons_),
	menus_(deps.commands, this),
	toasts_(this, icons_) {

	QGuiApplication::setWindowIcon(this->icons_.applicationIcon(APPLICATION_ICON_PATH));
	this->setWindowTitle(WINDOW_TITLE);
	this->setGeometry(launchGeometry());
	this->setWindowFlag(Qt::FramelessWindowHint, true);
	this->setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks | QMainWindow::AllowNestedDocks | QMainWindow::GroupedDragging);

	this->titleBar_ = new TitleBar(*this, this->icons_);
	this->setMenuWidget(this->titleBar_);
	new WindowResizer(*this);

	this->viewport_ = new ViewportPanel(deps.document, deps.commands, this->menus_, this->icons_, deps.renderer, deps.gameGui, deps.lua, this);
	this->setCentralWidget(this->viewport_);

	this->explorer_ = new ExplorerPanel(deps.document, this->menus_, this->icons_, this);
	this->toolbox_ = new ToolboxPanel(deps.document, this->icons_, deps.lua, this);
	this->properties_ = new PropertiesPanel(deps.document, this->icons_, this);
	this->properties_->setValuePicker([this](const std::string& picker, int mode, const QString& droppedPath, const std::string& property) -> std::optional<std::string> {
		if (picker == "video")
			return this->pickVideo(mode, droppedPath);

		if (picker == "skin" || picker == "font")
			return this->pickResource(picker == "skin", property);

		return std::nullopt;
	});
	this->output_ = new OutputPanel(deps.lua, this);
	this->output_->attachToLogger();
	this->output_->applySettings(deps.config.get());

	// Saved with the window state, so each needs a name.
	this->explorer_->setObjectName("ExplorerDock");
	// Not the name an earlier build saved: its saved place was below the Explorer, and the toolbox belongs on the left.
	this->toolbox_->setObjectName("ToolDock");
	this->properties_->setObjectName("PropertiesDock");
	this->output_->setObjectName("OutputDock");

	for (QDockWidget* dock : { static_cast<QDockWidget*>(this->explorer_), static_cast<QDockWidget*>(this->toolbox_), static_cast<QDockWidget*>(this->properties_), static_cast<QDockWidget*>(this->output_) })
		new DockTitleBar(*dock, this->icons_);

	this->arrangeDocks();

	this->recorder_ = new InputRecorder(*this, this->deps_.document);
	deps.document.onLoaded.connect([this]() -> void {
		std::string error;
		(void)this->recorder_->start(error);
	});
	{
		std::string error;
		(void)this->recorder_->start(error);
	}
	this->registerCommands();
	this->buildMenus();
	this->buildStatusBar();
	this->appliedFontSize_ = deps.config.get().fontSize;
	QObject::connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState) -> void {
		this->deps_.gameGui.setBackgroundSuspended(this->deps_.config.get().backgroundPauseUnfocused && qApp->applicationState() != Qt::ApplicationActive);
	});
	this->applySettings();
	this->restoreLayout();

	QObject::connect(this->viewport_, &ViewportPanel::onFirstFramePresented, this, &MainWindow::onFirstFramePresented);

	// A picked toolbox type is drawn on the canvas with a press and a drag; once used (or cancelled with Escape) the pick is undone.
	QObject::connect(this->toolbox_, &ToolboxPanel::onToolChanged, this, [this](const QString& type) -> void {
		this->viewport_->getViewportWidget()->setCreateTool(type.toStdString());
	});
	QObject::connect(this->viewport_->getViewportWidget(), &ViewportWidget::onCreateToolFinished, this->toolbox_, &ToolboxPanel::clearTool);

	QObject::connect(this->toolbox_, &ToolboxPanel::onManageAddonsRequested, this, [this]() -> void { this->showSettings(SettingsPage::Addons); });

	QObject::connect(this->toolbox_, &ToolboxPanel::onInsertRequested, this, [this](const QString& type) -> void {
		if (const std::optional<base::Uuid> parentId = this->deps_.document.getDefaultParentId())
			(void)this->deps_.document.createWidget(*parentId, type.toStdString());
	});

	// Doing anything else drops the pick: selecting a widget or changing a value means the user is no longer drawing.
	const auto dropTool = [this]() -> void { this->toolbox_->clearTool(); };
	deps.document.getSelection().onChanged.connect(dropTool);
	deps.document.getSelection().onPropertiesChanged.connect(dropTool);
	QObject::connect(this->viewport_, &ViewportPanel::canvasSizeChanged, this, [this](int width, int height) -> void {
		// The canvas the editor opens with next time.
		platform::Configuration& config = this->deps_.config.edit();
		if (config.canvasWidth != width || config.canvasHeight != height) {
			config.canvasWidth = width;
			config.canvasHeight = height;
			(void)this->deps_.config.save();
		}

		this->canvasLabel_->setText(QString("Canvas %1 x %2").arg(width).arg(height));
	});
	QObject::connect(this->viewport_, &ViewportPanel::onZoomChanged, this, [this](int percent) -> void {
		this->zoomLabel_->setText(QString("Zoom %1%").arg(percent));
	});

	deps.document.onLoaded.connect([this]() -> void {
		this->updateTitle();
		if (this->deps_.document.getLayoutPath().empty())
			return;

		const std::filesystem::path path = this->deps_.document.getLayoutPath();
		this->recentFiles_.add(path);

		// The picture is taken once the layout is drawn, if it is still the one that is open and nothing was changed.
		QTimer::singleShot(PREVIEW_DELAY_MILLISECONDS, this, [this, path]() -> void {
			if (this->deps_.document.getLayoutPath() == path && !this->deps_.document.isDirty())
				this->capturePreview(path);
		});
	});
	deps.document.onHistoryChanged.connect([this]() -> void {
		this->updateTitle();
	});

	deps.hotReload.onReloaded.connect([this](const std::string& name) -> void {
		if (!this->deps_.config.get().showHotReloadToasts)
			return;

		this->toasts_.show(Toasts::Type::Info, "Hot reloaded", QString::fromStdString(name));
	});

	deps.document.onOperationFailed.connect([this](std::string message) -> void {
		this->toasts_.show(Toasts::Type::Error, "Operation failed", QString::fromStdString(message));
	});
}

void ui::MainWindow::arrangeDocks() {
	for (QDockWidget* dock : { static_cast<QDockWidget*>(this->explorer_), static_cast<QDockWidget*>(this->toolbox_), static_cast<QDockWidget*>(this->properties_), static_cast<QDockWidget*>(this->output_) }) {
		dock->setFloating(false);
		this->removeDockWidget(dock);
	}

	this->addDockWidget(Qt::LeftDockWidgetArea, this->toolbox_);
	this->addDockWidget(Qt::RightDockWidgetArea, this->explorer_);
	this->splitDockWidget(this->explorer_, this->properties_, Qt::Vertical);
	this->addDockWidget(Qt::BottomDockWidgetArea, this->output_);

	// The side docks own the corners, so the output sits between the toolbox and the right side docks and does not run under them.
	this->setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
	this->setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
	this->setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
	this->setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);

	for (QDockWidget* dock : { static_cast<QDockWidget*>(this->explorer_), static_cast<QDockWidget*>(this->toolbox_), static_cast<QDockWidget*>(this->properties_), static_cast<QDockWidget*>(this->output_) })
		dock->show();

	this->explorer_->raise();

	const auto onGrid = [](double value) -> int { return static_cast<int>(value / SPACE_2) * SPACE_2; };
	// The docks are sized for a 16:9 window of the same height, so an ultra-wide window gets the docks of its 16:9 equivalent and the canvas gets the extra width.
	const double referenceWidth = std::min(static_cast<double>(this->width()), this->height() * 16.0 / 9.0);
	const int sideWidth = std::max(px(MIN_SIDE_DOCK_WIDTH), onGrid(referenceWidth * SIDE_DOCK_WIDTH_SHARE));

	// The toolbox is as wide as the dock column on the right, so both sides of the canvas match.
	this->resizeDocks({ this->explorer_, this->properties_ }, { sideWidth, sideWidth }, Qt::Horizontal);
	this->resizeDocks({ this->explorer_, this->properties_ }, { onGrid(this->height() * EXPLORER_HEIGHT_SHARE), onGrid(this->height() * PROPERTIES_HEIGHT_SHARE) }, Qt::Vertical);
	this->resizeDocks({ this->toolbox_ }, { sideWidth }, Qt::Horizontal);
	this->resizeDocks({ this->output_ }, { std::max(px(MIN_OUTPUT_HEIGHT), onGrid(this->height() * OUTPUT_HEIGHT_SHARE)) }, Qt::Vertical);
}

void ui::MainWindow::restoreLayout() {
	const platform::Configuration& config = this->deps_.config.get();

	if (!config.windowGeometry.empty())
		(void)this->restoreGeometry(QByteArray::fromBase64(QByteArray::fromStdString(config.windowGeometry)));

	if (!config.windowState.empty())
		(void)this->restoreState(QByteArray::fromBase64(QByteArray::fromStdString(config.windowState)), WINDOW_STATE_VERSION);
}

void ui::MainWindow::saveLayout() {
	platform::Configuration& config = this->deps_.config.edit();
	config.windowGeometry = this->saveGeometry().toBase64().toStdString();
	config.windowState = this->saveState(WINDOW_STATE_VERSION).toBase64().toStdString();
	(void)this->deps_.config.save();
}

void ui::MainWindow::closeEvent(QCloseEvent* event) {
	if (!this->confirmDiscard()) {
		event->ignore();
		return;
	}

	this->saveLayout();
	QMainWindow::closeEvent(event);
}

void ui::MainWindow::registerCommands() {
	editor::CommandRegistry& commands = this->deps_.commands;

	commands.add({ "file.new", "New Layout", { "Ctrl+N" }, {}, {}, [this]() -> void { this->newLayout(); } });
	commands.add({ "file.open", "Open Layout...", { "Ctrl+O" }, {}, {}, [this]() -> void { this->openLayout(); } });
	editor::Document& document = this->deps_.document;
	const auto hasLayout = [&document]() -> bool { return document.hasLayout(); };
	commands.add({ "file.save", "Save", { "Ctrl+S" }, hasLayout, {}, [this]() -> void { (void)this->saveDocument(); } });
	commands.add({ "file.saveAs", "Save As...", { "Ctrl+Shift+S" }, hasLayout, {}, [this]() -> void { (void)this->saveDocumentAs(); } });
	commands.add({ "file.exportJsonGui", "Export as JsonGui...", { "Ctrl+Shift+E" }, hasLayout, {}, [this]() -> void { this->exportDocument(editor::LayoutFormat::JsonGui); } });
	commands.add({ "file.exportGuiInterface", "Export as GuiInterface...", { "Ctrl+Alt+E" }, hasLayout, {}, [this]() -> void { this->exportDocument(editor::LayoutFormat::GuiInterface); } });
	commands.add({ "file.convertVideo", "Convert Video...", {}, {}, {}, [this]() -> void { this->convertVideo(); } });
	commands.add({ "file.runScript", "Run Lua Script...", { "Ctrl+Shift+R" }, {}, {}, [this]() -> void { this->runScript(); } });
	commands.add({ "file.settings", "Settings...", { "Ctrl+," }, {}, {}, [this]() -> void { this->showSettings(SettingsPage::General); } });
	commands.add({ "file.exit", "Exit", { "Ctrl+Q" }, {}, {}, [this]() -> void { this->close(); } });

	const auto addPanel = [this, &commands](const char* id, const char* text, const char* shortcut, QDockWidget* dock) -> void {
		commands.add({ id, text, { shortcut }, {}, [dock]() -> bool { return dock->isVisible(); }, [dock]() -> void { dock->setVisible(!dock->isVisible()); } });
	};
	addPanel("panel.explorer", "Explorer", "Ctrl+1", this->explorer_);
	addPanel("panel.properties", "Properties", "Ctrl+2", this->properties_);
	addPanel("panel.output", "Output", "Ctrl+3", this->output_);
	addPanel("panel.toolbox", "Toolbox", "Ctrl+4", this->toolbox_);

	commands.add({ "edit.rename", "Rename", { "F2" }, [&document]() -> bool { return document.getSelection().getNode() != nullptr; }, {}, [this]() -> void { this->explorer_->renameSelected(); } });
	commands.add({ "edit.addWidget", "Add Widget...", { "Ctrl+Shift+A" }, hasLayout, {}, [this]() -> void { this->explorer_->addWidget(); } });

	commands.add({ "view.resetLayout", "Reset Layout", {}, {}, {}, [this]() -> void { this->arrangeDocks(); } });

	commands.add({ "debug.recordInput", "Save Input Recording", { "F9" }, {}, {}, [this]() -> void { this->saveRecording(); } });
	commands.add({ "debug.replayInput", "Replay Last Recording", { "F10" }, [this]() -> bool { return !this->recorder_->getLastPath().empty() && !this->recorder_->isRecording() && !this->recorder_->isReplaying(); }, {}, [this]() -> void { this->replayLastRecording(); } });

	commands.add({ "help.startScreen", "Start Screen...", {}, {}, {}, [this]() -> void { this->showStartScreen(); } });
	commands.add({ "help.shortcuts", "Keyboard Shortcuts", {}, {}, {}, [this]() -> void { this->showSettings(SettingsPage::Keybindings); } });
}

void ui::MainWindow::showSettings(SettingsPage page) {
	if (!this->settings_) {
		this->settings_ = new SettingsDialog(this, this->icons_, this->thumbnails_, this->fileIcons_, this->deps_.browser, this->deps_.config, this->deps_.commands, this->deps_.lua);
		QObject::connect(this->settings_, &SettingsDialog::onChanged, this, &MainWindow::applySettings);

		// Opens over the middle of the window.
		this->settings_->move(this->geometry().center() - QPoint(this->settings_->width() / 2, this->settings_->height() / 2));
	}

	this->settings_->showPage(page);
}

void ui::MainWindow::showStartScreen() {
	if (!this->startScreen_) {
		this->startScreen_ = new StartScreenDialog(this, this->icons_, this->thumbnails_, this->deps_.fileSystem, this->deps_.config, this->recentFiles_);
		QObject::connect(this->startScreen_, &StartScreenDialog::onNewRequested, this, &MainWindow::newLayout);
		QObject::connect(this->startScreen_, &StartScreenDialog::onOpenRequested, this, &MainWindow::openLayout);
		QObject::connect(this->startScreen_, &StartScreenDialog::onTemplateRequested, this, [this](const QString& path) -> void { this->newFromTemplate(std::filesystem::path(path.toStdWString())); });
		QObject::connect(this->startScreen_, &StartScreenDialog::onRecentRequested, this, [this](const QString& path) -> void { this->openLayoutFile(std::filesystem::path(path.toStdWString())); });
		QObject::connect(this->startScreen_, &StartScreenDialog::onSettingsRequested, this, [this]() -> void { this->showSettings(SettingsPage::General); });
	}

	// The recent layouts and the templates may have changed since the last time.
	this->startScreen_->refresh(this->collectTemplates());

	// An editor that is in the background (it was started by a script, or a program is working it) shows the screen without taking the focus.
	this->startScreen_->setAttribute(Qt::WA_ShowWithoutActivating, !QApplication::activeWindow() || base::Automation::isActive());
	this->startScreen_->open();
}

void ui::MainWindow::showStartScreenIfEnabled() {
	if (this->deps_.config.get().showStartScreen)
		this->showStartScreen();
}

void ui::MainWindow::newLayout() {
	if (!this->confirmDiscard())
		return;

	if (!this->deps_.document.newLayout()) {
		LOG_ERROR(CATEGORY_UI, "Failed to create a new layout.");
		this->toasts_.show(Toasts::Type::Error, "Failed to create a new layout", "The loader could not make an empty layout.");
	}
}

std::vector<editor::LayoutTemplate> ui::MainWindow::collectTemplates() {
	std::vector<editor::LayoutTemplates::AddonSource> addons;
	for (const scripting::LuaRuntime::AddonInfo& addon : this->deps_.lua.getAddons()) {
		if (addon.loaded)
			addons.push_back({ addon.name, "$CONTENT_" + addon.id.toString() });
	}

	return editor::LayoutTemplates::collect(this->deps_.fileSystem, addons);
}

void ui::MainWindow::newFromTemplate(const std::filesystem::path& templatePath) {
	if (!this->confirmDiscard())
		return;

	if (!this->deps_.document.newFromTemplate(templatePath)) {
		LOG_ERROR(CATEGORY_UI, "Failed to start from the template {}.", templatePath);
		this->toasts_.show(Toasts::Type::Error, "Failed to start from the template", "The template could not be loaded. The Output panel has the reason.");
	}
}

void ui::MainWindow::capturePreview(const std::filesystem::path& layoutPath) {
	std::vector<uint8_t> pixels;
	uint32_t width = 0;
	uint32_t height = 0;
	if (!this->deps_.gameGui.captureCanvas(pixels, width, height) || width == 0 || height == 0)
		return;

	const QImage canvas(pixels.data(), static_cast<int>(width), static_cast<int>(height), static_cast<qsizetype>(width) * 4, QImage::Format_RGBA8888);
	const QImage preview = canvas.scaledToWidth(editor::LayoutPreviews::WIDTH, Qt::SmoothTransformation);

	QByteArray jpeg;
	QBuffer buffer(&jpeg);
	if (!buffer.open(QIODevice::WriteOnly) || !preview.save(&buffer, "JPG", PREVIEW_QUALITY))
		return;

	(void)this->deps_.fileSystem.writeFile(editor::LayoutPreviews::getCachePath(layoutPath), jpeg.constData(), static_cast<size_t>(jpeg.size()));
}

void ui::MainWindow::applyBackground() {
	const platform::Configuration& config = this->deps_.config.get();

	gamegui::BackgroundSettings settings;
	if (config.backgroundMode == "image")
		settings.mode = gamegui::BackgroundMode::Image;
	else if (config.backgroundMode == "video")
		settings.mode = gamegui::BackgroundMode::Video;
	else if (config.backgroundMode == "color")
		settings.mode = gamegui::BackgroundMode::Color;

	if (config.backgroundFit == "cover")
		settings.fit = gamegui::BackgroundFit::Cover;
	else if (config.backgroundFit == "stretch")
		settings.fit = gamegui::BackgroundFit::Stretch;

	settings.imagePath = config.backgroundImage;
	settings.videoPath = config.backgroundVideo;
	settings.dim = static_cast<float>(std::clamp(config.backgroundDim, 0, 100)) / 100.0f;
	settings.videoMaxHeight = std::clamp(config.backgroundVideoMaxHeight, 240, 4320);

	const QColor color(QString::fromStdString(config.backgroundColor));
	if (color.isValid()) {
		settings.color[0] = static_cast<float>(color.redF());
		settings.color[1] = static_cast<float>(color.greenF());
		settings.color[2] = static_cast<float>(color.blueF());
	}

	this->deps_.gameGui.setBackground(settings);
	this->deps_.gameGui.setBackgroundSuspended(config.backgroundPauseUnfocused && qApp->applicationState() != Qt::ApplicationActive);

	// The viewport only draws the GUI again when something changed.
	if (this->viewport_)
		this->viewport_->getViewportWidget()->requestRedraw(true);
}

void ui::MainWindow::applySettings() {
	const platform::Configuration& config = this->deps_.config.get();

	if (config.fontSize != this->appliedFontSize_) {
		this->appliedFontSize_ = config.fontSize;
		setBodyFontSize(*qApp, config.fontSize);
		this->deps_.styleSheets.reapply();
		rescaleFixedSizes();
	}

	this->output_->applySettings(config);
	this->viewport_->setSnapGridSize(config.snapGridSize);
	this->applyBackground();

	Q_EMIT this->onSettingsApplied();

	// The viewport toggles are start-up defaults; they are applied once, when the window is made.
	if (this->appliedStartupSettings_)
		return;

	this->appliedStartupSettings_ = true;

	const auto setChecked = [this](const char* id, bool wanted) -> void {
		const editor::Command* command = this->deps_.commands.find(id);
		if (command && command->isChecked && command->isChecked() != wanted)
			command->execute();
	};
	setChecked("view.showGrid", config.showGrid);
	setChecked("view.snapToGrid", config.snapToGrid);
	setChecked("view.showSnapGrid", config.showSnapGrid);
	setChecked("view.matchResolution", config.matchResolution);
}

void ui::MainWindow::buildMenus() {
	QMenuBar* bar = this->titleBar_->menuBar();

	// Empty ids are separators.
	const auto addCommands = [this](QMenu* menu, std::initializer_list<const char*> ids) -> void {
		for (const char* id : ids) {
			if (!id[0]) {
				menu->addSeparator();
				continue;
			}

			QAction* action = this->menus_.actionFor(std::string_view(id));
			if (action)
				menu->addAction(action);
			else
				LOG_ERROR(CATEGORY_UI, "The menu uses the unknown command '{}'.", id);
		}
	};

	QMenu* fileMenu = bar->addMenu("&File");
	addCommands(fileMenu, { "file.new", "file.open" });
	this->recentMenu_ = fileMenu->addMenu("Open Recent");
	QObject::connect(this->recentMenu_, &QMenu::aboutToShow, this, [this]() -> void { this->rebuildRecentMenu(); });
	addCommands(fileMenu, { "", "file.save", "file.saveAs" });
	QMenu* exportMenu = fileMenu->addMenu("Export");
	addCommands(exportMenu, { "file.exportJsonGui", "file.exportGuiInterface" });
	addCommands(fileMenu, { "", "file.convertVideo", "file.runScript", "", "file.settings", "", "file.exit" });

	QMenu* editMenu = bar->addMenu("&Edit");
	addCommands(editMenu, { "edit.undo", "edit.redo", "", "edit.addWidget", "edit.rename", "", "edit.cut", "edit.copy", "edit.paste", "", "edit.delete" });

	QMenu* viewMenu = bar->addMenu("&View");
	QMenu* panelsMenu = viewMenu->addMenu("Panels");
	addCommands(panelsMenu, { "panel.explorer", "panel.toolbox", "panel.properties", "panel.output" });

	QMenu* zoomMenu = viewMenu->addMenu("Zoom");
	addCommands(zoomMenu, { "view.zoomIn", "view.zoomOut", "view.resetZoom", "", "view.fit", "view.resetPan" });

	viewMenu->addSeparator();
	addCommands(viewMenu, { "view.showGrid", "view.snapToGrid", "view.showSnapGrid", "", "view.matchResolution", "view.livePreview", "", "view.testMode", "", "view.resetLayout" });

	QMenu* helpMenu = bar->addMenu("&Help");
	addCommands(helpMenu, { "help.startScreen", "help.shortcuts", "", "debug.recordInput", "debug.replayInput" });

	for (QMenu* menu : { fileMenu, exportMenu, editMenu, viewMenu, panelsMenu, zoomMenu, helpMenu }) {
		QObject::connect(menu, &QMenu::aboutToShow, this, [this]() -> void {
			this->menus_.refresh();
		});
	}
}

void ui::MainWindow::buildStatusBar() {
	this->zoomLabel_ = new QLabel("Zoom 100%", this);
	this->canvasLabel_ = new QLabel(QString("Canvas %1 x %2").arg(this->deps_.gameGui.getRenderTargetWidth()).arg(this->deps_.gameGui.getRenderTargetHeight()), this);
	this->memoryLabel_ = new QLabel(this);

	this->statusBar()->addPermanentWidget(this->zoomLabel_);
	this->statusBar()->addPermanentWidget(this->canvasLabel_);
	this->statusBar()->addPermanentWidget(this->memoryLabel_);

	this->updateMemoryLabel();

	QObject::connect(&this->statsTimer_, &QTimer::timeout, this, [this]() -> void {
		this->updateMemoryLabel();
	});

	this->statsTimer_.start(STATS_INTERVAL_MILLISECONDS);
}

void ui::MainWindow::updateMemoryLabel() {
	const ProcessStats stats = readProcessStats(this->deps_.renderer.getD3D11Device());
	this->memoryLabel_->setText(QString::fromStdString(std::format("RAM {:.0f} MB | VRAM {:.0f} / {:.0f} MB", stats.cpuMegabytes, stats.gpuMegabytes, stats.gpuBudgetMegabytes)));
}

void ui::MainWindow::updateTitle() {
	const editor::Document& document = this->deps_.document;
	if (!document.hasLayout()) {
		this->setWindowTitle(QString(WINDOW_TITLE));
		return;
	}

	const QString name = document.getLayoutPath().empty() ? QStringLiteral("Untitled") : QString::fromStdString(document.getLayoutPath().generic_string());
	this->setWindowTitle(QString("%1%2 - %3").arg(document.isDirty() ? QStringLiteral("*") : QString(), name, WINDOW_TITLE));
}

void ui::MainWindow::openLayout() {
	editor::FilePickerRequest request;
	request.title = "Open Layout";
	request.defaultPath = this->lastLayoutPath_.parent_path().string();
	request.defaultContentPath = this->lastLayoutContentPath_;
	request.extensions = { ".regui", ".gui", ".layout" };

	const std::optional<editor::FilePickerResult> result = FilePickerDialog::pick(this, this->deps_.browser, request, this->icons_, this->thumbnails_, this->fileIcons_);
	if (!result)
		return;

	if (!result->isValid()) {
		LOG_ERROR(CATEGORY_UI, "Invalid layout selection.");
		return;
	}

	this->lastLayoutPath_ = result->selectedPath;
	this->lastLayoutContentPath_ = result->contentPath;

	this->openLayoutFile(result->getFullPath());
}

void ui::MainWindow::openLayoutFile(const std::filesystem::path& fullPath) {
	if (!this->confirmDiscard())
		return;

	if (!this->deps_.fileSystem.exists(fullPath)) {
		LOG_ERROR(CATEGORY_UI, "The layout {} does not exist anymore.", fullPath);
		this->toasts_.show(Toasts::Type::Error, "Failed to open the layout", "The file does not exist anymore.");
		this->recentFiles_.remove(fullPath);
		return;
	}

	LOG_INFO(CATEGORY_UI, "Opening layout: {}", fullPath);

	std::string error;
	if (!this->files_.open(fullPath, error)) {
		LOG_ERROR(CATEGORY_UI, "Failed to open the layout {}: {}", fullPath, error);
		this->toasts_.show(Toasts::Type::Error, "Failed to open the layout", QString::fromStdString(error));
	}
}

void ui::MainWindow::rebuildRecentMenu() {
	this->recentMenu_->clear();

	const std::vector<std::filesystem::path> entries = this->recentFiles_.getEntries();
	this->recentMenu_->setEnabled(!entries.empty());

	const QFontMetrics metrics(this->recentMenu_->font());
	int number = 1;
	for (const std::filesystem::path& entry : entries) {
		const QString path = QString::fromStdString(entry.generic_string());
		const QString shown = metrics.elidedText(path, Qt::ElideMiddle, px(RECENT_MENU_TEXT_WIDTH)).replace('&', "&&");

		QAction* action = this->recentMenu_->addAction(number <= 9 ? QString("&%1  %2").arg(number).arg(shown) : shown);

		// The icon tells the format of the file, which the ending alone makes easy to miss in a long path.
		const std::optional<editor::LayoutFormat> format = editor::LayoutFiles::getFormat(entry);
		QString formatName = "layout";
		if (format) {
			const char* iconName = "relayout";
			formatName = "ReGui layout";
			if (*format == editor::LayoutFormat::JsonGui) {
				iconName = "jsongui";
				formatName = "JsonGui";
			} else if (*format == editor::LayoutFormat::GuiInterface) {
				iconName = "guiinterface";
				formatName = "GuiInterface";
			}

			action->setIcon(this->icons_.icon(std::string("$RGE_DATA/Icons/format-") + iconName + ".svg", RECENT_ICON_SIZE, this->recentMenu_->palette().color(QPalette::Text)));
		}

		action->setToolTip(path + "\nFormat: " + formatName);

		QObject::connect(action, &QAction::triggered, this, [this, entry]() -> void { this->openLayoutFile(entry); });
		++number;
	}

	if (entries.empty())
		return;

	this->recentMenu_->addSeparator();
	QObject::connect(this->recentMenu_->addAction("Clear Recent"), &QAction::triggered, this, [this]() -> void { this->recentFiles_.clear(); });
}

bool ui::MainWindow::confirmDiscard() {
	const editor::Document& document = this->deps_.document;
	if (!document.isDirty())
		return true;

	const QString name = document.getLayoutPath().empty() ? QStringLiteral("Untitled") : QString::fromStdString(document.getLayoutPath().generic_string());
	const QString message = QString("Do you want to save the changes to %1?").arg(name);
	const int answer = ConfirmDialog::ask(this, this->icons_, "Unsaved changes", message, WARNING_ICON, { { "Save", true }, { "Don't Save", false }, { "Cancel", false } });

	if (answer == 0)
		return this->saveDocument();

	return answer == 1;
}

std::optional<std::filesystem::path> ui::MainWindow::pickSavePath(const QString& title, const QString& confirmText, const std::string& defaultExtension, const std::vector<std::string>& extensions) {
	editor::FilePickerRequest request;
	request.title = title.toStdString();
	request.confirmText = confirmText.toStdString();
	request.defaultPath = this->lastLayoutPath_.parent_path().string();
	request.defaultContentPath = this->lastLayoutContentPath_;
	const std::string stem = this->deps_.document.getLayoutPath().stem().string();
	request.defaultFileName = (stem.empty() ? std::string("Untitled") : stem) + defaultExtension;
	request.defaultExtension = defaultExtension;
	request.isSaving = true;
	request.extensions = extensions;

	const std::optional<editor::FilePickerResult> result = FilePickerDialog::pick(this, this->deps_.browser, request, this->icons_, this->thumbnails_, this->fileIcons_);
	if (!result || !result->isValid())
		return std::nullopt;

	this->lastLayoutPath_ = result->selectedPath;
	this->lastLayoutContentPath_ = result->contentPath;

	const std::filesystem::path target = result->getFullPath();
	if (this->deps_.fileSystem.exists(target)) {
		const QString message = QString("%1 already exists. Do you want to replace it?").arg(QString::fromStdString(result->selectedPath.filename().generic_string()));
		if (ConfirmDialog::ask(this, this->icons_, "Replace file", message, WARNING_ICON, { { "Replace", false }, { "Cancel", true } }) != 0)
			return std::nullopt;
	}

	return target;
}

bool ui::MainWindow::writeDocument(const std::filesystem::path& target) {
	std::string error;
	if (!this->files_.save(target, error)) {
		LOG_ERROR(CATEGORY_UI, "Failed to save the layout {}: {}", target, error);
		this->toasts_.show(Toasts::Type::Error, "Failed to save the layout", QString::fromStdString(error));
		return false;
	}

	this->updateTitle();
	this->recentFiles_.add(target);
	this->capturePreview(target);
	this->toasts_.show(Toasts::Type::Info, "Layout saved", QString::fromStdString(target.generic_string()));
	return true;
}

bool ui::MainWindow::saveDocument() {
	if (!this->deps_.document.hasLayout())
		return false;

	// A layout from the game's files, or one without a known format, needs a place of its own first.
	const std::filesystem::path& path = this->deps_.document.getLayoutPath();
	if (!editor::LayoutFiles::canWrite(path) || !editor::LayoutFiles::getFormat(path))
		return this->saveDocumentAs();

	return this->writeDocument(path);
}

bool ui::MainWindow::saveDocumentAs() {
	if (!this->deps_.document.hasLayout())
		return false;

	const std::optional<editor::LayoutFormat> current = editor::LayoutFiles::getFormat(this->deps_.document.getLayoutPath());
	const std::string defaultExtension = editor::LayoutFiles::getExtension(current.value_or(editor::LayoutFormat::Relayout));

	std::vector<std::string> extensions;
	for (const editor::LayoutFormat format : { editor::LayoutFormat::Relayout, editor::LayoutFormat::JsonGui, editor::LayoutFormat::GuiInterface })
		extensions.push_back(editor::LayoutFiles::getExtension(format));

	const std::optional<std::filesystem::path> target = this->pickSavePath("Save Layout As", "Save", defaultExtension, extensions);
	return target && this->writeDocument(*target);
}

void ui::MainWindow::exportDocument(editor::LayoutFormat format) {
	if (!this->deps_.document.hasLayout())
		return;

	const std::string extension = editor::LayoutFiles::getExtension(format);
	const bool isJsonGui = format == editor::LayoutFormat::JsonGui;
	const std::optional<std::filesystem::path> target = this->pickSavePath(isJsonGui ? "Export as JsonGui" : "Export as GuiInterface", "Export", extension, { extension });
	if (!target)
		return;

	std::string error;
	if (!this->files_.exportLayout(format, *target, error)) {
		LOG_ERROR(CATEGORY_UI, "Failed to export the layout {}: {}", *target, error);
		this->toasts_.show(Toasts::Type::Error, "Failed to export the layout", QString::fromStdString(error));
		return;
	}

	this->toasts_.show(Toasts::Type::Info, "Layout exported", QString::fromStdString(target->generic_string()));
}

std::optional<std::string> ui::MainWindow::toContentPath(const std::filesystem::path& physical) const {
	std::error_code error;
	const std::filesystem::path target = std::filesystem::weakly_canonical(physical, error);
	if (error)
		return std::nullopt;

	for (const std::shared_ptr<platform::UgcMod>& mod : this->deps_.ugc.getMods()) {
		const std::optional<std::filesystem::path> root = this->deps_.fileSystem.resolve(mod->getContentPath());
		if (!root)
			continue;

		const std::filesystem::path relative = target.lexically_relative(std::filesystem::weakly_canonical(*root, error));
		if (relative.empty() || *relative.begin() == "..")
			continue;

		return (mod->getContentPath() / relative).generic_string();
	}

	return std::nullopt;
}

std::optional<std::string> ui::MainWindow::convertVideoFile(const QString& file) {
	VideoConverterDialog dialog(this, this->icons_, this->thumbnails_, this->fileIcons_, this->deps_.browser, this->deps_.fileSystem, this->deps_.cache, this->deps_.config);
	dialog.setInput(file);
	dialog.exec();

	if (dialog.getConvertedPath().empty())
		return std::nullopt;

	return dialog.getConvertedPath();
}

std::optional<std::string> ui::MainWindow::pickResource(bool isSkin, const std::string& property) {
	constexpr int TEMPLATE_PREVIEW_WIDTH = 160;
	constexpr int TEMPLATE_PREVIEW_HEIGHT = 40;

	editor::Selection& selection = this->deps_.document.getSelection();

	QString current;
	if (const size_t index = selection.findPropertyIndex(property); index != static_cast<size_t>(-1) && index < selection.getValues().size())
		current = QString::fromStdString(selection.getValues()[index].text);

	// What the widget is drawn with in MyGUI says which skins are made for it.
	std::string widgetType;
	if (const editor::LayoutTreeNode* node = selection.getNode()) {
		if (const std::shared_ptr<const editor::PropertySchema> schema = this->deps_.document.getWidgetInfo(node->type))
			widgetType = schema->widgetType;
	}

	std::vector<ResourcePickerDialog::Entry> entries;
	ResourcePickerDialog::Options options;

	const auto toImage = [](const gamegui::PreviewImage& picture) -> QImage {
		if (picture.pixels.empty())
			return QImage();

		return QImage(picture.pixels.data(), static_cast<int>(picture.width), static_cast<int>(picture.height), static_cast<qsizetype>(picture.width) * 4, QImage::Format_RGBA8888).copy();
	};

	gamegui::ResourceCatalog& catalog = this->deps_.gameGui.getResources();
	gamegui::ResourcePreview& preview = this->deps_.gameGui.getPreview();
	if (isSkin) {
		options.title = "Choose a skin";
		options.headers = { "Made for", "Texture", "Size" };
		options.internalText = "Also show the parts that skins are built from";
		options.previewKind = ResourcePickerDialog::PreviewKind::Skin;
		if (!widgetType.empty())
			options.fitText = QString("Only skins for a %1").arg(QString::fromStdString(widgetType));

		auto skins = std::make_shared<std::map<QString, gamegui::SkinInfo>>();
		for (const gamegui::SkinInfo& skin : catalog.getSkins()) {
			(*skins)[QString::fromStdString(skin.name)] = skin;

			ResourcePickerDialog::Entry& entry = entries.emplace_back();
			entry.name = QString::fromStdString(skin.name);
			entry.source = QString::fromStdString(skin.source);
			entry.isFit = widgetType.empty() || skin.widgetTypes.empty() || std::ranges::find(skin.widgetTypes, widgetType) != skin.widgetTypes.end();
			// A template has no size of its own; a button-like size shows it well.
			if (skin.width > 0 && skin.height > 0)
				entry.defaultSize = QSize(skin.width, skin.height);
			else if (skin.isTemplate)
				entry.defaultSize = QSize(TEMPLATE_PREVIEW_WIDTH, TEMPLATE_PREVIEW_HEIGHT);

			QStringList types;
			for (const std::string& type : skin.widgetTypes)
				types << QString::fromStdString(type);

			// Nothing in the game's layouts uses it alone, so it is a part of another skin. What a mod adds is always shown.
			entry.isInternal = skin.widgetTypes.empty() && skin.source == gamegui::ResourceCatalog::GAME_SOURCE;

			const QString texture = skin.isTemplate ? QString("Template") : skin.texture.empty() ? QString("None") : QString::fromStdString(skin.texture);
			entry.cells = { types.join(", "), texture, skin.width > 0 ? QString("%1 x %2").arg(skin.width).arg(skin.height) : QString() };
		}

		options.provider = [skins, widgetType, &catalog, &preview, toImage](const QString& name, const QSize& size, const QString&, int state) -> ResourcePickerDialog::Picture {
			ResourcePickerDialog::Picture picture;
			const auto found = skins->find(name);
			if (found == skins->end())
				return picture;

			const gamegui::SkinInfo& skin = found->second;

			// The widget it is drawn on: the type being edited if the skin is made for it, else the one the game's layouts use it on.
			std::string type = "Widget";
			if (std::ranges::find(skin.widgetTypes, widgetType) != skin.widgetTypes.end())
				type = widgetType;
			else if (!skin.widgetTypes.empty())
				type = skin.widgetTypes.front();

			const gamegui::PreviewImage drawn = preview.renderSkin(skin.name, type, size.width(), size.height(), static_cast<gamegui::SkinState>(state));
			picture.image = toImage(drawn);
			picture.error = QString::fromStdString(drawn.error);

			for (const std::array<int, 4>& part : catalog.getSkinParts(skin.name, size.width(), size.height()))
				picture.parts.emplace_back(part[0], part[1], part[2], part[3]);

			QStringList lines;
			lines << QString("<b>%1</b>").arg(name.toHtmlEscaped());
			lines << QString("Kind: %1").arg(skin.isTemplate ? "template, a skin of a widget with parts" : "skin");
			lines << QString("Drawn on a: %1").arg(QString::fromStdString(type).toHtmlEscaped());
			if (!skin.isTemplate) {
				lines << QString("Texture: %1").arg(skin.texture.empty() ? QString("none") : QString::fromStdString(skin.texture).toHtmlEscaped());
				lines << QString("Made for a size of: %1 x %2").arg(skin.width).arg(skin.height);
				lines << QString("Pieces: %1, states: %2").arg(skin.partCount).arg(skin.stateCount);
			}

			lines << QString("From: %1").arg(QString::fromStdString(skin.source).toHtmlEscaped());
			picture.info = lines.join("<br>");
			return picture;
		};
	} else {
		options.title = "Choose a font";
		options.headers = { "Size", "Spacing", "File", "Characters" };
		options.previewKind = ResourcePickerDialog::PreviewKind::Font;

		auto fonts = std::make_shared<std::map<QString, gamegui::FontInfo>>();
		for (const gamegui::FontInfo& font : catalog.getFonts()) {
			(*fonts)[QString::fromStdString(font.name)] = font;

			ResourcePickerDialog::Entry& entry = entries.emplace_back();
			entry.name = QString::fromStdString(font.name);
			entry.source = QString::fromStdString(font.source);

			const QString characters = QString::fromStdString(font.characters);
			entry.cells = { QString::number(font.size), QString::number(font.letterSpacing), QString::fromStdString(font.file), font.hasAllCharacters ? QString("All of the file") : characters.left(40) };
			entry.toolTip = font.hasAllCharacters ? QString() : characters;
		}

		options.provider = [fonts, &preview, toImage](const QString& name, const QSize& size, const QString& text, int) -> ResourcePickerDialog::Picture {
			ResourcePickerDialog::Picture picture;
			const auto found = fonts->find(name);
			if (found == fonts->end())
				return picture;

			const gamegui::FontInfo& font = found->second;
			const gamegui::PreviewImage drawn = preview.renderText(font.name, text.toStdString(), size.width(), size.height());
			picture.image = toImage(drawn);
			picture.error = QString::fromStdString(drawn.error);

			QStringList lines;
			lines << QString("<b>%1</b>").arg(name.toHtmlEscaped());
			lines << QString("File: %1").arg(QString::fromStdString(font.file).toHtmlEscaped());
			lines << QString("Size: %1, letter spacing: %2").arg(font.size).arg(font.letterSpacing);
			lines << QString("Characters: %1").arg(font.hasAllCharacters ? QString("all of the font file") : QString::number(QString::fromStdString(font.characters).size()));
			lines << QString("From: %1").arg(QString::fromStdString(font.source).toHtmlEscaped());
			picture.info = lines.join("<br>");
			return picture;
		};
	}

	return ResourcePickerDialog::pick(this, this->icons_, std::move(entries), current, options);
}

std::optional<std::string> ui::MainWindow::pickVideo(int mode, const QString& droppedPath) {
	static const QStringList VIDEO_ENDINGS = { "mp4", "mov", "mkv", "webm", "avi" };

	if (mode == 1) {
		editor::FilePickerRequest request;
		request.title = "Choose a video to convert";
		request.confirmText = "Choose";
		request.allowComputer = true;
		request.defaultContentPath = editor::COMPUTER_ROOT;
		request.defaultPath = this->lastVideoFolder_;
		request.extensions = { ".mp4", ".mov", ".mkv", ".webm", ".avi" };

		const std::optional<editor::FilePickerResult> result = FilePickerDialog::pick(this, this->deps_.browser, request, this->icons_, this->thumbnails_, this->fileIcons_);
		if (!result || !result->isValid() || !result->isComputer())
			return std::nullopt;

		this->lastVideoFolder_ = result->selectedPath.parent_path();
		return this->convertVideoFile(QString::fromStdString(result->getFullPath()));
	}

	if (mode == -1) {
		const QFileInfo info(droppedPath);
		if (info.isDir() && info.fileName().endsWith(".revideo", Qt::CaseInsensitive)) {
			const std::optional<std::string> contentPath = this->toContentPath(std::filesystem::path(droppedPath.toStdWString()));
			if (!contentPath) {
				this->toasts_.show(Toasts::Type::Error, "Not in a mod", "The folder is not inside a mod the editor knows, so the game could not find it. Move it into a mod.");
				return std::nullopt;
			}

			return contentPath;
		}

		if (info.isFile() && VIDEO_ENDINGS.contains(info.suffix(), Qt::CaseInsensitive))
			return this->convertVideoFile(droppedPath);

		this->toasts_.show(Toasts::Type::Error, "Not a video", "Drop a .revideo folder, or a video file (mp4, mov, mkv, webm, avi) to convert it.");
		return std::nullopt;
	}

	editor::FilePickerRequest request;
	request.title = "Choose a converted video";
	request.confirmText = "Choose";
	request.allowDirectorySelection = true;
	const std::optional<editor::FilePickerResult> result = FilePickerDialog::pick(this, this->deps_.browser, request, this->icons_, this->thumbnails_, this->fileIcons_);
	if (!result || !result->isValid())
		return std::nullopt;

	if (!QString::fromStdString(result->selectedPath.generic_string()).endsWith(".revideo", Qt::CaseInsensitive)) {
		this->toasts_.show(Toasts::Type::Error, "Not a converted video", "Choose a .revideo folder.");
		return std::nullopt;
	}

	return result->getFullPath();
}

void ui::MainWindow::convertVideo() {
	VideoConverterDialog dialog(this, this->icons_, this->thumbnails_, this->fileIcons_, this->deps_.browser, this->deps_.fileSystem, this->deps_.cache, this->deps_.config);
	dialog.exec();
}

void ui::MainWindow::runScript() {
	editor::FilePickerRequest request;
	request.title = "Run Lua Script";
	request.defaultPath = this->lastScriptPath_.parent_path().string();
	request.defaultContentPath = this->lastScriptContentPath_;
	request.extensions = { ".lua" };

	const std::optional<editor::FilePickerResult> result = FilePickerDialog::pick(this, this->deps_.browser, request, this->icons_, this->thumbnails_, this->fileIcons_);
	if (!result)
		return;

	if (!result->isValid()) {
		LOG_ERROR(CATEGORY_UI, "Invalid script selection.");
		return;
	}

	this->lastScriptPath_ = result->selectedPath;
	this->lastScriptContentPath_ = result->contentPath;

	if (!this->deps_.lua.runFile(result->getFullPath()))
		this->toasts_.show(Toasts::Type::Error, "The script failed", QString::fromStdString(result->selectedPath.filename().generic_string()));
}
