#include <Windows.h>
#include <sal.h>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Text/Strings.hpp>

#include <UI/Workbench/Heartbeat.hpp>
#include <UI/Workbench/MainWindow.hpp>
#include <UI/Workbench/Splash.hpp>
#include <UI/Workbench/StyleSheets.hpp>
#include <UI/Workbench/Theme.hpp>

#include <Editor/Commands/CommandRegistry.hpp>
#include <Editor/Commands/EditCommands.hpp>
#include <Editor/Content/ContentBrowser.hpp>
#include <Editor/Document/Document.hpp>

#include <GameGui/GameGui.hpp>

#include <Base/HotReload/HotReloadManager.hpp>

#include <Platform/Cache/CacheStore.hpp>
#include <Platform/Config/Config.hpp>
#include <Platform/FileSystem/FileSystem.hpp>
#include <Platform/Paths.hpp>
#include <Platform/Steam/SteamClient.hpp>
#include <Platform/Steam/UgcCatalog.hpp>

#include <Render/Renderer.hpp>

#include <Scripting/LuaRuntime.hpp>

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qtypes.h>

#include <QtWidgets/QMessageBox>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qmessagebox.h>

#include <cstdlib>
#include <memory>
#include <string_view>

constexpr const char* APPLICATION_TITLE = "ReGui Layout Editor";

static int fail(std::string_view step) {
	LOG_ERROR(CATEGORY_GENERAL, "Failed to start: {}.", step);

	const QString message = QString("Failed to start: %1. See Logs/ReGuiEditor_latest.log.").arg(QString::fromUtf8(step.data(), static_cast<qsizetype>(step.size())));
	QMessageBox::critical(nullptr, APPLICATION_TITLE, message);
	return 1;
}

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR commandLine, _In_ int) {
	LOG_INFO(CATEGORY_GENERAL, "Command line: {}", base::toUtf8(commandLine));

	int argumentCount = __argc;
	QApplication qt(argumentCount, __argv);

	const auto fileSystem = std::make_unique<platform::FileSystem>();

	// Everything that reloads when its files change registers here; the heartbeat below keeps it going.
	const auto hotReload = std::make_unique<base::HotReloadManager>();

	const auto steam = std::make_unique<platform::SteamClient>();
	if (!steam->initialize()) return fail("Steam");

	if (!platform::mountStandardPaths(*fileSystem, *steam)) return fail("Paths");

	const auto cache = std::make_unique<platform::CacheStore>(*fileSystem);

	if (!ui::applyTheme(qt, *fileSystem)) return fail("Theme");

	ui::StyleSheets styleSheets(qt, *fileSystem, *hotReload);
	if (!styleSheets.load()) return fail("Style sheets");

	ui::Splash splash(*fileSystem, 5);

	splash.beginStep("Loading configuration");
	const auto config = std::make_unique<platform::Config>(*fileSystem);
	if (!config->initialize()) return fail("Config");
	ui::setBodyFontSize(qt, config->get().fontSize);
	styleSheets.reapply();

	splash.beginStep("Finding mods");
	const auto ugc = std::make_unique<platform::UgcCatalog>(*fileSystem, *steam, *hotReload);
	if (!ugc->initialize()) return fail("UGC");

	splash.beginStep("Starting renderer");
	const auto renderer = std::make_unique<rend::Renderer>(*fileSystem, *cache);
	if (!renderer->init()) return fail("Renderer");

	splash.beginStep("Loading game GUI");
	const auto gameGui = std::make_unique<gamegui::GameGui>(gamegui::GameGui::Deps{
		.renderer = *renderer,
		.fileSystem = *fileSystem,
		.cache = *cache,
		.config = config->get(),
		.status = [&splash](std::string_view text) -> void { splash.setStatus(text); }
	});
	if (!gameGui->initialize()) return fail("Game GUI");

	splash.beginStep("Starting scripting");
	const auto lua = std::make_unique<scripting::LuaRuntime>(scripting::LuaRuntime::Deps{ *fileSystem, *gameGui, *hotReload });
	if (!lua->initialize()) return fail("Scripting");

	const auto document = std::make_unique<editor::Document>(*lua);
	const auto browser = std::make_unique<editor::ContentBrowser>(*fileSystem, *ugc);

	editor::CommandRegistry commands;
	editor::registerEditCommands(commands, *document);
	commands.loadOverrides(config->get().keybindings);

	// Declared after everything it uses, so it is destroyed first.
	ui::MainWindow window(ui::MainWindowDeps{
		.document = *document,
		.browser = *browser,
		.commands = commands,
		.config = *config,
		.fileSystem = *fileSystem,
		.ugc = *ugc,
		.renderer = *renderer,
		.gameGui = *gameGui,
		.lua = *lua,
		.hotReload = *hotReload,
		.styleSheets = styleSheets
	});

	ui::Heartbeat heartbeat(
		[&](float step) -> void {
			// A resolution change on another thread owns the GUI until it is done.
			if (gameGui->isBusy())
				return;

			lua->fixedUpdate(step);
			document->poll(step);
		},
		[&]() -> void {
			steam->runCallbacks();

			// Reloads touch the GUI, which belongs to a resolution change on another thread while that runs.
			if (!gameGui->isBusy())
				hotReload->update();
		}
	);

	QObject::connect(&window, &ui::MainWindow::onFirstFramePresented, [&]() -> void {
		splash.finish(&window);
		gameGui->setStatusSink({});
	});

	window.show();
	return qt.exec();
}
