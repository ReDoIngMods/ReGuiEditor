#include "MainWindow.hpp"

#include "OutputPanel.hpp"
#include "ProcessStats.hpp"
#include "StyleSheets.hpp"
#include "Theme.hpp"
#include "Toasts.hpp"

#include <UI/Explorer/ExplorerPanel.hpp>
#include <UI/FilePicker/FilePickerDialog.hpp>
#include <UI/Properties/PropertiesPanel.hpp>
#include <UI/Viewport/ViewportPanel.hpp>
#include <UI/Widgets/DockTitleBar.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Widgets/TitleBar.hpp>
#include <UI/Widgets/WindowResizer.hpp>

#include <Base/HotReload/HotReloadManager.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Text/PathFormatter.hpp> // VCIC-Excluded

#include <Editor/Commands/Command.hpp>
#include <Editor/Commands/CommandRegistry.hpp>
#include <Editor/Content/ContentBrowser.hpp>
#include <Editor/Document/Document.hpp>

#include <GameGui/GameGui.hpp>

#include <Platform/Config/Config.hpp>

#include <Render/Renderer.hpp>

#include <Scripting/LuaRuntime.hpp>

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtGui/QAction>
#include <QtGui/QCursor>
#include <QtGui/QFontMetrics>
#include <QtGui/QGuiApplication>
#include <QtGui/QScreen>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QStyle>

#include <algorithm>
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
	this->properties_ = new PropertiesPanel(deps.document, this->icons_, this);
	this->output_ = new OutputPanel(deps.lua, this);
	this->output_->attachToLogger();
	this->output_->applySettings(deps.config.get());

	// Saved with the window state, so each needs a name.
	this->explorer_->setObjectName("ExplorerDock");
	this->properties_->setObjectName("PropertiesDock");
	this->output_->setObjectName("OutputDock");

	this->setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
	this->setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);

	for (QDockWidget* dock : { static_cast<QDockWidget*>(this->explorer_), static_cast<QDockWidget*>(this->properties_), static_cast<QDockWidget*>(this->output_) })
		new DockTitleBar(*dock, this->icons_);

	this->arrangeDocks();

	this->registerCommands();
	this->buildMenus();
	this->buildStatusBar();
	this->appliedFontSize_ = deps.config.get().fontSize;
	this->applySettings();
	this->restoreLayout();

	QObject::connect(this->viewport_, &ViewportPanel::onFirstFramePresented, this, &MainWindow::onFirstFramePresented);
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
		this->recentFiles_.add(this->deps_.document.getLayoutPath());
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
	for (QDockWidget* dock : { static_cast<QDockWidget*>(this->explorer_), static_cast<QDockWidget*>(this->properties_), static_cast<QDockWidget*>(this->output_) }) {
		dock->setFloating(false);
		this->removeDockWidget(dock);
	}

	this->addDockWidget(Qt::RightDockWidgetArea, this->explorer_);
	this->splitDockWidget(this->explorer_, this->properties_, Qt::Vertical);
	this->addDockWidget(Qt::BottomDockWidgetArea, this->output_);

	for (QDockWidget* dock : { static_cast<QDockWidget*>(this->explorer_), static_cast<QDockWidget*>(this->properties_), static_cast<QDockWidget*>(this->output_) })
		dock->show();

	const auto onGrid = [](double value) -> int { return static_cast<int>(value / SPACE_2) * SPACE_2; };
	const int sideWidth = std::max(px(MIN_SIDE_DOCK_WIDTH), onGrid(this->width() * SIDE_DOCK_WIDTH_SHARE));

	this->resizeDocks({ this->explorer_, this->properties_ }, { sideWidth, sideWidth }, Qt::Horizontal);
	this->resizeDocks({ this->explorer_, this->properties_ }, { onGrid(this->height() * EXPLORER_HEIGHT_SHARE), onGrid(this->height() * PROPERTIES_HEIGHT_SHARE) }, Qt::Vertical);
	this->resizeDocks({ this->output_ }, { std::max(px(MIN_OUTPUT_HEIGHT), onGrid(this->height() * OUTPUT_HEIGHT_SHARE)) }, Qt::Vertical);
}

void ui::MainWindow::restoreLayout() {
	const platform::Configuration& config = this->deps_.config.get();

	if (!config.windowGeometry.empty())
		(void)this->restoreGeometry(QByteArray::fromBase64(QByteArray::fromStdString(config.windowGeometry)));

	if (!config.windowState.empty())
		(void)this->restoreState(QByteArray::fromBase64(QByteArray::fromStdString(config.windowState)));
}

void ui::MainWindow::saveLayout() {
	platform::Configuration& config = this->deps_.config.edit();
	config.windowGeometry = this->saveGeometry().toBase64().toStdString();
	config.windowState = this->saveState().toBase64().toStdString();
	(void)this->deps_.config.save();
}

void ui::MainWindow::closeEvent(QCloseEvent* event) {
	this->saveLayout();
	QMainWindow::closeEvent(event);
}

void ui::MainWindow::registerCommands() {
	editor::CommandRegistry& commands = this->deps_.commands;

	commands.add({ "file.open", "Open Layout...", { "Ctrl+O" }, {}, {}, [this]() -> void { this->openLayout(); } });
	commands.add({ "file.runScript", "Run Lua Script...", { "Ctrl+Shift+R" }, {}, {}, [this]() -> void { this->runScript(); } });
	commands.add({ "file.settings", "Settings...", { "Ctrl+," }, {}, {}, [this]() -> void { this->showSettings(SettingsPage::General); } });
	commands.add({ "file.exit", "Exit", { "Ctrl+Q" }, {}, {}, [this]() -> void { this->close(); } });

	const auto addPanel = [this, &commands](const char* id, const char* text, QDockWidget* dock) -> void {
		commands.add({ id, text, {}, {}, [dock]() -> bool { return dock->isVisible(); }, [dock]() -> void { dock->setVisible(!dock->isVisible()); } });
	};
	addPanel("panel.explorer", "Explorer", this->explorer_);
	addPanel("panel.properties", "Properties", this->properties_);
	addPanel("panel.output", "Output", this->output_);

	commands.add({ "view.resetLayout", "Reset Layout", {}, {}, {}, [this]() -> void { this->arrangeDocks(); } });

	commands.add({ "help.shortcuts", "Keyboard Shortcuts", {}, {}, {}, [this]() -> void { this->showSettings(SettingsPage::Keybindings); } });
}

void ui::MainWindow::showSettings(SettingsPage page) {
	if (!this->settings_) {
		this->settings_ = new SettingsDialog(this, this->icons_, this->deps_.config, this->deps_.commands);
		QObject::connect(this->settings_, &SettingsDialog::onChanged, this, &MainWindow::applySettings);

		// Opens over the middle of the window.
		this->settings_->move(this->geometry().center() - QPoint(this->settings_->width() / 2, this->settings_->height() / 2));
	}

	this->settings_->showPage(page);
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
	addCommands(fileMenu, { "file.open", "file.runScript", "", "file.settings", "", "file.exit" });

	QMenu* editMenu = bar->addMenu("&Edit");
	addCommands(editMenu, { "edit.undo", "edit.redo", "", "edit.cut", "edit.copy", "edit.paste", "", "edit.delete" });

	QMenu* viewMenu = bar->addMenu("&View");
	QMenu* panelsMenu = viewMenu->addMenu("Panels");
	addCommands(panelsMenu, { "panel.explorer", "panel.properties", "panel.output" });

	QMenu* zoomMenu = viewMenu->addMenu("Zoom");
	addCommands(zoomMenu, { "view.zoomIn", "view.zoomOut", "view.resetZoom", "", "view.fit", "view.resetPan" });

	viewMenu->addSeparator();
	addCommands(viewMenu, { "view.showGrid", "view.snapToGrid", "view.showSnapGrid", "", "view.matchResolution", "view.livePreview", "", "view.testMode", "", "view.resetLayout" });

	QMenu* helpMenu = bar->addMenu("&Help");
	addCommands(helpMenu, { "help.shortcuts" });

	for (QMenu* menu : { fileMenu, editMenu, viewMenu, panelsMenu, zoomMenu, helpMenu }) {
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
	const QString path = QString::fromStdString(this->deps_.document.getLayoutPath().generic_string());
	this->setWindowTitle(path.isEmpty() ? QString(WINDOW_TITLE) : QString("%1 - %2").arg(path, WINDOW_TITLE));
}

void ui::MainWindow::openLayout() {
	editor::FilePickerRequest request;
	request.title = "Open Layout";
	request.defaultPath = this->lastLayoutPath_.parent_path().string();
	request.defaultContentPath = this->lastLayoutContentPath_;
	request.extensions = { ".relayout", ".gui", ".layout" };

	const std::optional<editor::FilePickerResult> result = FilePickerDialog::pick(this, this->deps_.browser, request, this->icons_, this->thumbnails_, this->fileIcons_);
	if (!result)
		return;

	if (!result->isValid()) {
		LOG_ERROR(CATEGORY_UI, "Invalid layout selection.");
		return;
	}

	this->lastLayoutPath_ = result->selectedPath;
	this->lastLayoutContentPath_ = result->contentPath;

	const std::filesystem::path fullPath = result->getFullPath();
	LOG_INFO(CATEGORY_UI, "Opening layout: {}", fullPath);

	if (!this->deps_.document.loadLayout(fullPath)) {
		LOG_ERROR(CATEGORY_UI, "Failed to load the layout: {}", fullPath);
		this->toasts_.show(Toasts::Type::Error, "Failed to load the layout", QString::fromStdString(fullPath.generic_string()));
	}
	this->recentFiles_.add(target);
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
