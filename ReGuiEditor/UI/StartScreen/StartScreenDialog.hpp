#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <Editor/Files/LayoutTemplates.hpp>

#include <QtCore/qtmetamacros.h>
#include <QtCore/QHash>
#include <QtCore/QPointer>
#include <QtCore/QString>

#include <string>
#include <vector>

class QCheckBox;
class QEvent;
class QListWidget;
class QLabel;
class QPushButton;
class QShowEvent;
class QStackedWidget;
class QImage;

namespace editor {
	class RecentFiles;
}

namespace platform {
	class Config;
	class FileSystem;
}

namespace ui {
	class IconCache;
	class ThumbnailLoader;

	// What the editor shows when it starts, and under Help > Start Screen: new, open and new-from-template buttons, the layouts that were open lately,
	// the starter layouts, a few links and whether to show this at the next start. Choosing anything closes it and asks the window to do it.
	class StartScreenDialog final : public FramelessDialog {
		Q_OBJECT

		static constexpr int DIALOG_WIDTH = 800;
		static constexpr int DIALOG_HEIGHT = 440;
		static constexpr int SIDE_WIDTH = 280;
		static constexpr int LOGO_WIDTH = 200;
		// A row shows a picture of the layout, 16:9. Without one it shows the icon of the format in the same place.
		static constexpr int THUMBNAIL_WIDTH = 96;
		static constexpr int THUMBNAIL_HEIGHT = 54;
		static constexpr int ROW_HEIGHT = 66;
		static constexpr int ICON_SIZE = 32; // The icons in Data/Icons/large are drawn for this size
		static constexpr int PATH_ROLE = Qt::UserRole;
		static constexpr int RECENT_PAGE = 0;
		static constexpr int TEMPLATE_PAGE = 1;
		static constexpr const char* ICON_COLOUR = "#B4B8BF";
		static constexpr const char* FALLBACK_ICON = "$RGE_DATA/Icons/large/file.svg";
		static constexpr const char* TEMPLATE_ICON = "$RGE_DATA/Icons/large/format-relayout.svg";
		static constexpr const char* REPOSITORY_URL = "https://github.com/ReDoIngMods/ReGuiEditor";
		static constexpr const char* ISSUES_URL = "https://github.com/ReDoIngMods/ReGuiEditor/issues";

		IconCache& icons_;
		ThumbnailLoader& thumbnails_;
		platform::FileSystem& fileSystem_;
		platform::Config& config_;
		const editor::RecentFiles& recentFiles_;

		QStackedWidget* pages_ = nullptr;
		QPushButton* recentTab_ = nullptr;
		QPushButton* templateTab_ = nullptr;
		QListWidget* recent_ = nullptr;
		QLabel* emptyRecent_ = nullptr;
		QListWidget* templates_ = nullptr;
		QLabel* emptyTemplates_ = nullptr;
		QPushButton* newLayout_ = nullptr;
		QCheckBox* showOnStartup_ = nullptr;

		// The label of each row that waits for a picture, by the path of the picture.
		QMultiHash<QString, QPointer<QLabel>> pendingPictures_;

		void centerOnParent();
		void showPage(int page);

		// The second line of the chosen row is drawn lighter, so that it can be read on the accent colour.
		static void markPicked(QListWidget& list);

		// A row of a list: an icon and two lines of text.
		void addRow(QListWidget& list, const QString& icon, const QString& title, const QString& detail, const QString& path, const QString& toolTip, Qt::TextElideMode elide, const std::string& picturePath);

		// Shows a picture in the box of a row.
		void setPicture(QLabel& box, const QImage& image) const;
		void pictureReady(const QString& path, const QImage& image);
	public:
		StartScreenDialog(QWidget* parent, IconCache& icons, ThumbnailLoader& thumbnails, platform::FileSystem& fileSystem, platform::Config& config, const editor::RecentFiles& recentFiles);

		// Fills the lists again: the recent layouts, and the templates that are given. Shows the setting for the start-up as it is now.
		void refresh(const std::vector<editor::LayoutTemplate>& templates);

		// The screen stays in the middle of its window while the window moves, resizes or maximizes.
		bool eventFilter(QObject* watched, QEvent* event) override;

	protected:
		void showEvent(QShowEvent* event) override;

	Q_SIGNALS:
		void onNewRequested();
		void onOpenRequested();
		void onRecentRequested(const QString& path);
		void onTemplateRequested(const QString& path);
		void onSettingsRequested();
	};
}
