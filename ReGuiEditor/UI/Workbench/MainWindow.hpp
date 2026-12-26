#pragma once
#include "Menus.hpp"
#include "Toasts.hpp"

#include <Editor/Files/LayoutFiles.hpp>
#include <Editor/Files/LayoutTemplates.hpp>
#include <Editor/Files/RecentFiles.hpp>

#include <UI/FilePicker/FileIcons.hpp>
#include <UI/Settings/SettingsDialog.hpp>
#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/ThumbnailLoader.hpp>

#include <QtCore/qcoreevent.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qtimer.h>
#include <QtCore/qtmetamacros.h>

#include <QtWidgets/qmainwindow.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

class QLabel;
class QMenu;
class QMenuBar;

namespace editor {
	class CommandRegistry;
	class ContentBrowser;
	class Document;
}

namespace gamegui {
	class GameGui;
}

namespace base {
	class HotReloadManager;
	class ICache;
}

namespace platform {
	class Config;
	class FileSystem;
	class UgcCatalog;
}

namespace rend {
	class Renderer;
}

namespace scripting {
	class ApiRegistry;
	class LuaRuntime;
}

namespace ui {
	class ExplorerPanel;
	class InputRecorder;
	class ToolboxPanel;
	class OutputPanel;
	class TitleBar;
	class PropertiesPanel;
	class SettingsDialog;
	class StartScreenDialog;
	class StyleSheets;
	class ViewportPanel;

	struct MainWindowDeps {
		editor::Document& document;
		editor::ContentBrowser& browser;
		editor::CommandRegistry& commands;
		platform::Config& config;
		platform::FileSystem& fileSystem;
		platform::UgcCatalog& ugc;
		rend::Renderer& renderer;
		gamegui::GameGui& gameGui;
		scripting::LuaRuntime& lua;
		base::HotReloadManager& hotReload;
		base::ICache& cache;
		StyleSheets& styleSheets;
	};

	class MainWindow : public QMainWindow {
		Q_OBJECT

		static constexpr const char* WINDOW_TITLE = "ReGui Layout Editor";
		static constexpr const char* WARNING_ICON = "$RGE_DATA/Icons/status-warning.svg";
		static constexpr const char* APPLICATION_ICON_PATH = "$RGE_DATA/Images/icon.ico";
		// The docks start as a share of the window; the minimums are what a 1600 x 900 window gets.
		static constexpr double SIDE_DOCK_WIDTH_SHARE = 0.16;
		static constexpr double EXPLORER_HEIGHT_SHARE = 0.42;
		static constexpr double PROPERTIES_HEIGHT_SHARE = 0.47;
		static constexpr double OUTPUT_HEIGHT_SHARE = 0.19;
		static constexpr int MIN_SIDE_DOCK_WIDTH = 256;
		static constexpr int MIN_OUTPUT_HEIGHT = 168;
		static constexpr int STATS_INTERVAL_MILLISECONDS = 500;
		static constexpr int RECENT_MENU_TEXT_WIDTH = 480;
		static constexpr int RECENT_ICON_SIZE = 16;
		// The layout needs a moment on the screen before its picture is taken.
		static constexpr int PREVIEW_DELAY_MILLISECONDS = 2500;
		static constexpr int PREVIEW_QUALITY = 85; // JPEG: the canvas has a photo behind it, which a PNG keeps at ten times the size
		// A layout saved by an earlier version of the docks is not restored: the toolbox and the corners changed the arrangement.
		static constexpr int WINDOW_STATE_VERSION = 2;
		static constexpr double LAUNCH_SCREEN_FRACTION = 0.90; // of the side that limits the window

		MainWindowDeps deps_;
		editor::LayoutFiles files_;
		editor::RecentFiles recentFiles_;

		IconCache icons_;
		ThumbnailLoader thumbnails_;
		FileIcons fileIcons_;
		Menus menus_;
		Toasts toasts_;

		ViewportPanel* viewport_ = nullptr;
		ExplorerPanel* explorer_ = nullptr;
		ToolboxPanel* toolbox_ = nullptr;
		PropertiesPanel* properties_ = nullptr;
		OutputPanel* output_ = nullptr;
		InputRecorder* recorder_ = nullptr;
		SettingsDialog* settings_ = nullptr;
		StartScreenDialog* startScreen_ = nullptr;
		bool appliedStartupSettings_ = false;
		int appliedFontSize_ = 0;
		TitleBar* titleBar_ = nullptr;
		QMenu* recentMenu_ = nullptr;

		QLabel* zoomLabel_ = nullptr;
		QLabel* canvasLabel_ = nullptr;
		QLabel* memoryLabel_ = nullptr;
		QTimer statsTimer_;

		std::filesystem::path lastLayoutPath_;
		std::filesystem::path lastLayoutContentPath_;
		std::filesystem::path lastScriptPath_;
		std::filesystem::path lastScriptContentPath_;

		// The largest 16:9 window within LAUNCH_SCREEN_FRACTION of the usable screen, centred.
		[[nodiscard]] static QRect launchGeometry();

		void registerCommands();
		void arrangeDocks();
		void restoreLayout();
		void saveLayout();
		void buildMenus();
		void applySettings();
		// Gives the canvas the background of the settings, and stops a video in it while the editor is not the active window.
		void applyBackground();
		void showSettings(SettingsPage page);
		void showStartScreen();
		void newLayout();
		void newFromTemplate(const std::filesystem::path& templatePath);

		// Draws the canvas into the small picture the start screen shows for a layout file.
		void capturePreview(const std::filesystem::path& layoutPath);

		// The starter layouts of the editor and of the addons that are on.
		[[nodiscard]] std::vector<editor::LayoutTemplate> collectTemplates();
		void saveRecording();
		void replayLastRecording();
		void buildStatusBar();

		void updateTitle();
		void updateMemoryLabel();
		void openLayout();
		// Opens a file after asking what to do with unsaved changes.
		void openLayoutFile(const std::filesystem::path& fullPath);
		void rebuildRecentMenu();

		// Asks what to do with unsaved changes. False when the user wants to keep working.
		[[nodiscard]] bool confirmDiscard();
		[[nodiscard]] std::optional<std::filesystem::path> pickSavePath(const QString& title, const QString& confirmText, const std::string& defaultExtension, const std::vector<std::string>& extensions);
		bool writeDocument(const std::filesystem::path& target);
		bool saveDocument();
		bool saveDocumentAs();
		void exportDocument(editor::LayoutFormat format);
		void runScript();
		void convertVideo();
		std::filesystem::path lastVideoFolder_; // Where the last video to convert was chosen, for the next picker
		// The value of a "video" picker property: a $CONTENT_ path of a .revideo folder, or empty when nothing was chosen. See PropertiesPanel::ValuePicker.
		[[nodiscard]] std::optional<std::string> pickVideo(int mode, const QString& droppedPath);
		[[nodiscard]] std::optional<std::string> convertVideoFile(const QString& file);
		// The name of a skin or a font, chosen from the list of what is available. `property` is the one being edited, whose value is the one to start at.
		[[nodiscard]] std::optional<std::string> pickResource(bool isSkin, const std::string& property);
		[[nodiscard]] std::optional<std::string> toContentPath(const std::filesystem::path& physical) const;
	public:
		explicit MainWindow(const MainWindowDeps& deps);

		// Opens the start screen, if the settings want it at start-up.
		void showStartScreenIfEnabled();

		void showToast(Toasts::Type type, const QString& title, const QString& message, int durationMilliseconds = 0) { this->toasts_.show(type, title, message, durationMilliseconds); }

		// Adds the operations that work the window (view, screenshots, input, settings, toasts, recent files) to the API registry.
		void registerApi(scripting::ApiRegistry& api);

	protected:
		void closeEvent(QCloseEvent* event) override;

	public:

	Q_SIGNALS:
		// The first frame of the viewport reached the screen.
		void onFirstFramePresented();

		// The settings were changed and applied.
		void onSettingsApplied();
	};
}
