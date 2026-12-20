#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <Platform/Config/Config.hpp>

#include <QtCore/qtmetamacros.h>
#include <QtCore/QString>

#include <string>
#include <vector>

class QKeySequenceEdit;
class QVBoxLayout;
class QLabel;
class QLineEdit;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace editor {
	class CommandRegistry;
	class ContentBrowser;
}

namespace scripting {
	class LuaRuntime;
}

namespace ui {
	class FileIcons;
	class IconCache;
	class ThumbnailLoader;

	enum class SettingsPage {
		General,
		Appearance,
		Background,
		Viewport,
		Console,
		Addons,
		Keybindings
	};

	// The editor's settings in their own window. Changes apply and are saved as they are made.
	class SettingsDialog final : public FramelessDialog {
		Q_OBJECT

		static constexpr const char* WARNING_ICON = "$RGE_DATA/Icons/status-warning.svg";

		platform::Config& config_;
		editor::CommandRegistry& commands_;
		scripting::LuaRuntime& lua_;
		editor::ContentBrowser& browser_;
		IconCache& icons_;
		ThumbnailLoader& thumbnails_;
		FileIcons& fileIcons_;

		QStackedWidget* pages_ = nullptr;

		QLineEdit* shortcutFilter_ = nullptr;
		QTreeWidget* shortcutTree_ = nullptr;
		QKeySequenceEdit* shortcutEdit_ = nullptr;
		QLabel* shortcutMessage_ = nullptr;

		[[nodiscard]] QWidget* buildGeneralPage();
		[[nodiscard]] QWidget* buildAppearancePage();
		[[nodiscard]] QWidget* buildBackgroundPage();
		[[nodiscard]] QWidget* buildViewportPage();
		[[nodiscard]] QWidget* buildConsolePage();
		[[nodiscard]] QWidget* buildAddonsPage();
		[[nodiscard]] QWidget* buildKeybindingsPage();

		[[nodiscard]] QWidget* buildPage(SettingsPage page);
		void rebuildPages();

		// A checkbox row bound to a bool of the configuration.
		// Returns the row, so a page can hide it.
		QWidget* addToggle(QVBoxLayout* layout, QWidget* page, const QString& title, const QString& description, bool platform::Configuration::* member);

		// Asks for a file of the computer with the editor's file picker; an empty string when none was chosen.
		[[nodiscard]] QString pickFile(const QString& title, const QString& current, const std::vector<std::string>& extensions);

		// Ends a page: fills the rest and adds its "Reset page" button.
		// A page whose last widget fills the rest has no stretch of its own.
		[[nodiscard]] QWidget* finishPage(QVBoxLayout* layout, QWidget* page, SettingsPage which, bool addStretch = true);

		void resetPage(SettingsPage page);
		void resetAll();

		void save();

		void rebuildShortcutTree();
		void refreshShortcutRow(QTreeWidgetItem* item) const;
		void applyShortcutFilter();
		void selectedShortcutChanged();
		void applyEditedShortcut();
		void setSelectedShortcuts(std::vector<std::string> shortcuts);
		[[nodiscard]] std::string selectedCommandId() const;
	public:
		SettingsDialog(QWidget* parent, IconCache& icons, ThumbnailLoader& thumbnails, FileIcons& fileIcons, editor::ContentBrowser& browser, platform::Config& config, editor::CommandRegistry& commands, scripting::LuaRuntime& lua);

		void showPage(SettingsPage page);

	Q_SIGNALS:
		// A setting changed and was saved; apply it.
		void onChanged();
	};
}
