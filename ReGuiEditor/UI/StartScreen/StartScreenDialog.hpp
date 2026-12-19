#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <QtCore/qtmetamacros.h>
#include <QtCore/QString>

class QCheckBox;
class QEvent;
class QListWidget;
class QLabel;
class QPushButton;
class QShowEvent;

namespace editor {
	class RecentFiles;
}

namespace platform {
	class Config;
	class FileSystem;
}

namespace ui {
	class IconCache;

	// What the editor shows when it starts, and under Help > Start Screen: new and open buttons, the layouts that were open lately, a few links and
	// whether to show this at the next start. Choosing anything closes it and asks the window to do it.
	class StartScreenDialog final : public FramelessDialog {
		Q_OBJECT

		static constexpr int DIALOG_WIDTH = 800;
		static constexpr int DIALOG_HEIGHT = 440;
		static constexpr int SIDE_WIDTH = 280;
		static constexpr int LOGO_WIDTH = 200;
		static constexpr int ROW_HEIGHT = 48;
		static constexpr int ICON_SIZE = 16;
		static constexpr const char* ICON_COLOUR = "#B4B8BF";
		static constexpr int PATH_ROLE = Qt::UserRole;
		static constexpr const char* REPOSITORY_URL = "https://github.com/ReDoIngMods/ReGuiEditor";
		static constexpr const char* ISSUES_URL = "https://github.com/ReDoIngMods/ReGuiEditor/issues";

		IconCache& icons_;
		platform::Config& config_;
		const editor::RecentFiles& recentFiles_;

		QListWidget* recent_ = nullptr;
		QLabel* empty_ = nullptr;
		QPushButton* newLayout_ = nullptr;
		QCheckBox* showOnStartup_ = nullptr;

		void centerOnParent();
	public:
		StartScreenDialog(QWidget* parent, IconCache& icons, platform::FileSystem& fileSystem, platform::Config& config, const editor::RecentFiles& recentFiles);

		// Fills the list of recent layouts again, and shows the setting for the start-up as it is now.
		void refresh();

		// The screen stays in the middle of its window while the window moves, resizes or maximizes.
		bool eventFilter(QObject* watched, QEvent* event) override;

	protected:
		void showEvent(QShowEvent* event) override;

	public:

	Q_SIGNALS:
		void onNewRequested();
		void onOpenRequested();
		void onRecentRequested(const QString& path);
		void onSettingsRequested();
	};
}
