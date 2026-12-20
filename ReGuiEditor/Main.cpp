#include <Windows.h>
#include <sal.h>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Text/Strings.hpp>

#include <UI/Workbench/Heartbeat.hpp>
#include <UI/Workbench/MainWindow.hpp>
#include <UI/Security/ProtectedFilesWarning.hpp>
#include <UI/Widgets/IconCache.hpp>
#include <UI/Workbench/Splash.hpp>
#include <UI/Workbench/StyleSheets.hpp>
#include <UI/Workbench/Theme.hpp>

#include <Editor/Commands/CommandRegistry.hpp>
#include <Editor/Api/DocumentApi.hpp>
#include <Editor/Api/ScriptApi.hpp>
#include <Editor/Api/VideoApi.hpp>
#include <Video/Converter.hpp>
#include <Editor/Commands/EditCommands.hpp>
#include <Editor/Content/ContentBrowser.hpp>
#include <Editor/Document/Document.hpp>
#include <Editor/Mcp/McpServer.hpp>

#include <GameGui/GameGui.hpp>

#include <Base/HotReload/HotReloadManager.hpp>

#include <Platform/Audio/AudioEngine.hpp>
#include <Platform/Cache/CacheStore.hpp>
#include <Platform/Config/Config.hpp>
#include <Platform/FileSystem/FileSystem.hpp>
#include <Platform/Paths.hpp>
#include <Platform/Steam/SteamClient.hpp>
#include <Platform/Steam/UgcCatalog.hpp>

#include <Render/Renderer.hpp>

#include <Scripting/Api/ApiRegistry.hpp>
#include <Platform/Security/ProtectedFiles.hpp>
#include <Scripting/LuaRuntime.hpp>

#include <algorithm>
#include <QtCore/QElapsedTimer>
#include <QtCore/qmetaobject.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>
#include <QtCore/qtypes.h>

#include <QtWidgets/QMessageBox>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qmessagebox.h>

#include <cstdlib>
#include <memory>
#include <string_view>

constexpr const char* APPLICATION_TITLE = "ReGui Layout Editor";
constexpr int MCP_TOAST_MILLISECONDS = 10 * 1000;
constexpr int FRAME_TIMER_MILLISECONDS = 8;
constexpr float MAX_FRAME_STEP_SECONDS = 5.0f;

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

	// The files that must never be edited are checked before anything runs; changed ones are shown in a window of their own.
	ui::IconCache securityIcons(*fileSystem);
	const std::vector<platform::ProtectedFileViolation> violations = platform::ProtectedFiles::check(*fileSystem);
	if (!violations.empty() && !ui::ProtectedFilesWarning::confirm(securityIcons, violations)) {
		LOG_ERROR(CATEGORY_GENERAL, "The user did not accept the changed protected files; exiting.");
		return 1;
	}

	ui::Splash splash(*fileSystem, 5);

	splash.beginStep("Loading configuration");
	const auto config = std::make_unique<platform::Config>(*fileSystem);
	if (!config->initialize()) return fail("Config");
	ui::setBodyFontSize(qt, config->get().fontSize);
	styleSheets.reapply();

	// Sound loads in the background and only plays while Test Mode is open. Declared before the GUI, which plays through it.
	const auto audio = std::make_unique<platform::AudioEngine>(*fileSystem, steam->getInstallDirectory());
	const auto applySoundSettings = [&]() -> void {
		const platform::Configuration& settings = config->get();
		audio->setEnabled(settings.soundEnabled);
		audio->setVolume(static_cast<float>(settings.soundVolume) / 100.0f);

		if (settings.soundEnabled)
			audio->start();
	};
	applySoundSettings();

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
		.audio = *audio,
		.status = [&splash](std::string_view text) -> void { splash.setStatus(text); }
	});
	if (!gameGui->initialize()) return fail("Game GUI");

	splash.beginStep("Starting scripting");
	// What scripts and the MCP server can do with the editor; filled in as the parts of the editor come up.
	scripting::ApiRegistry api;
	const auto lua = std::make_unique<scripting::LuaRuntime>(scripting::LuaRuntime::Deps{ *fileSystem, *gameGui, *hotReload, api, *ugc, *config });
	if (!lua->initialize()) return fail("Scripting");

	const auto document = std::make_unique<editor::Document>(*lua);
	const auto browser = std::make_unique<editor::ContentBrowser>(*fileSystem, *ugc);

	editor::CommandRegistry commands;
	editor::registerEditCommands(commands, *document);
	commands.loadOverrides(config->get().keybindings);

	editor::registerDocumentApi(api, editor::DocumentApiDeps{ *document, commands, *browser, *fileSystem });
	editor::registerScriptApi(api, editor::ScriptApiDeps{ *lua, *fileSystem });
	editor::registerVideoApi(api, editor::VideoApiDeps{ *fileSystem, *cache, *gameGui });

	// The effects and sound banks of the mod the layout is in.
	document->onLoaded.connect([&]() -> void {
		const std::string path = document->getLayoutPath().generic_string();
		const std::string root = path.substr(0, path.find('/'));
		if (root.starts_with("$CONTENT_"))
			gameGui->loadModContent(root);
	});

	// A converted video has a soundtrack bank and an effect that the game's effect sets do not know yet.
	video::Converter::setFinishedHandler([gui = gameGui.get()](const std::string& outputDir) -> void {
		const std::string root = outputDir.substr(0, outputDir.find('/'));
		if (root.starts_with("$CONTENT_"))
			QMetaObject::invokeMethod(qApp, [gui, root]() -> void { gui->loadModContent(root, true); }, Qt::QueuedConnection);
	});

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
		.cache = *cache,
		.styleSheets = styleSheets
	});

	window.registerApi(api);

	// Declared after the window and everything it works on, so it stops first.
	editor::McpServer mcp(api);
	const auto applyMcpSettings = [&]() -> void {
		const platform::Configuration& settings = config->get();
		const uint16_t port = static_cast<uint16_t>(settings.mcpPort);

		if (mcp.isRunning() && (!settings.mcpEnabled || mcp.getPort() != port))
			mcp.stop();

		if (settings.mcpEnabled && !mcp.isRunning() && !mcp.start(port))
			LOG_ERROR(CATEGORY_MCP, "The MCP server could not start: {}", mcp.getError());
	};
	// Moving the server while a tool of its own changes the settings would cut that tool's answer short, so it waits for the next turn of the event loop.
	QObject::connect(&window, &ui::MainWindow::onSettingsApplied, &window, [&]() -> void {
		applySoundSettings();
		QTimer::singleShot(0, &window, applyMcpSettings);
	});
	applyMcpSettings();

	mcp.onClientConnected.connect([&window](std::string name) -> void {
		window.showToast(ui::Toasts::Type::Info, "MCP client connected", QString::fromStdString(name), MCP_TOAST_MILLISECONDS);
	});
	mcp.onClientDisconnected.connect([&window](std::string name) -> void {
		window.showToast(ui::Toasts::Type::Info, "MCP client disconnected", QString::fromStdString(name), MCP_TOAST_MILLISECONDS);
	});

	// What must move smoothly (a video) is driven faster than the 40 Hz of the fixed step, with the real time between the calls.
	QTimer frameTimer;
	QElapsedTimer frameClock;
	frameTimer.setInterval(FRAME_TIMER_MILLISECONDS);
	frameTimer.setTimerType(Qt::PreciseTimer);
	QObject::connect(&frameTimer, &QTimer::timeout, &frameTimer, [&]() -> void {
		// Not cut short at a tenth of a second: a video has to keep up with its sound after the editor stalled (decoding a picture), and the sound did not wait.
		// Nanoseconds: restart() returns whole milliseconds and drops the rest each time, which made the clock run about 7% slow.
		const float step = std::min(static_cast<float>(static_cast<double>(frameClock.nsecsElapsed()) / 1.0e9), MAX_FRAME_STEP_SECONDS);
		frameClock.restart();
		if (!gameGui->isBusy())
			lua->frameUpdate(step);
	});
	frameClock.start();
	frameTimer.start();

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
			if (!gameGui->isBusy()) {
				hotReload->update();
				audio->update();
				mcp.pump();
			}
		}
	);

	QObject::connect(&window, &ui::MainWindow::onFirstFramePresented, [&]() -> void {
		splash.finish(&window);
		gameGui->setStatusSink({});
		window.showStartScreenIfEnabled();
	});

	window.show();
	return qt.exec();
}
