#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <QtCore/QString>
#include <QtGui/QImage>

#include <cstdint>
#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QModelIndex;
class QPixmap;
class QStackedWidget;
class QStandardItem;
class QStandardItemModel;
class QToolButton;
class QTreeView;

namespace editor {
	class ContentBrowser;
	struct FilePickerRequest;
	struct FilePickerResult;
}

namespace ui {
	class FileIcons;
	class IconCache;
	class ThumbnailLoader;

	class FilePickerDialog : public FramelessDialog {
		Q_OBJECT

		static constexpr int ROLE_THUMBNAIL_PATH = Qt::UserRole + 1;
		static constexpr int ROLE_ENTRY_NAME = Qt::UserRole;
		static constexpr int ROLE_ENTRY_IS_DIRECTORY = Qt::UserRole + 1;

		static constexpr int MODS_REFRESH_MILLISECONDS = 250;
		// The place of the Computer mode that lists the drives.
		static inline const QString DRIVES_PLACE = QStringLiteral("::drives");

		static constexpr int FILE_ICON_SIZE = 16;
		static constexpr int NAV_ICON_SIZE = 24;
		static constexpr int NAV_BUTTON_SIZE = 28;
		static constexpr int BUTTON_WIDTH = 80;
		static constexpr int SEARCH_WIDTH = 192;

		static constexpr int HEADER_ROW_HEIGHT = 28;
		static constexpr int NAME_COLUMN = 0;
		static constexpr int TYPE_COLUMN = 1;
		static constexpr int MODIFIED_COLUMN = 2;
		static constexpr int SIZE_COLUMN = 3;

		static constexpr const char* UP_ICON = "$RGE_DATA/Icons/arrow-up.svg";
		static constexpr const char* REFRESH_ICON = "$RGE_DATA/Icons/refresh.svg";
		static constexpr const char* NEW_FOLDER_ICON = "$RGE_DATA/Icons/plus.svg";
		static constexpr const char* DELETE_ICON = "$RGE_DATA/Icons/trash.svg";
		static constexpr const char* WARNING_ICON = "$RGE_DATA/Icons/status-warning.svg";

		editor::ContentBrowser& browser_;
		ThumbnailLoader& thumbnails_;
		FileIcons& fileIcons_;
		IconCache& pickerIcons_;

		QLineEdit* modSearch_ = nullptr;
		QTreeView* modTree_ = nullptr;
		QStandardItemModel* modModel_ = nullptr;

		QToolButton* contentModeButton_ = nullptr;
		QToolButton* computerModeButton_ = nullptr;
		QToolButton* upButton_ = nullptr;
		QToolButton* newFolderButton_ = nullptr;
		QToolButton* deleteButton_ = nullptr;
		QLineEdit* pathEdit_ = nullptr;
		QLineEdit* fileSearch_ = nullptr;
		QStackedWidget* filePages_ = nullptr;
		QTreeView* fileTree_ = nullptr;
		QStandardItemModel* fileModel_ = nullptr;
		QLabel* message_ = nullptr;

		QLineEdit* fileName_ = nullptr;
		QDialogButtonBox* buttons_ = nullptr;

		// Guards the selection handlers while rows are rebuilt from the browser.
		bool isSyncing_ = false;

		uint64_t seenModsRevision_ = 0;

		// Lower-case file name endings that are listed; empty lists every file.
		std::vector<QString> extensions_;

		FilePickerDialog(QWidget* parent, editor::ContentBrowser& browser, const editor::FilePickerRequest& request, IconCache& icons, ThumbnailLoader& thumbnails, FileIcons& fileIcons);

		[[nodiscard]] static QString toQString(const std::filesystem::path& path);
		[[nodiscard]] static std::filesystem::path toPath(const QString& text);
		[[nodiscard]] static QString formatFileSize(uint64_t size);
		[[nodiscard]] static QString formatWriteTime(time_t writeTime);
		[[nodiscard]] static QPixmap makeThumbnailPixmap(const QImage& image);
		[[nodiscard]] static QStandardItem* makeHeaderItem(const QString& text);
		[[nodiscard]] static QStandardItem* makeNoteItem(const QString& text);
		[[nodiscard]] static QStandardItem* makeFileCell(const QString& text, bool isDirectory);

		void rebuildMods();
		void rebuildPlaces();
		void createFolder();
		void startRename();
		void deleteSelected();
		void showError(const QString& message);
		void setComputerMode(bool enabled);
		void rebuildFiles();
		void syncContentSelection();
		void syncFileSelection();
		void syncPath();
		void syncFooter();
		void syncAll();

		void applyThumbnail(const QString& path, const QImage& image);
		void onModClicked(const QModelIndex& index);
		void onFileClicked(const QModelIndex& index);
		void onFileActivated(const QModelIndex& index);
		void tryAccept();
	public:
		// Shows the dialog modally. Empty if the user cancelled.
		[[nodiscard]] static std::optional<editor::FilePickerResult> pick(QWidget* parent, editor::ContentBrowser& browser, const editor::FilePickerRequest& request, IconCache& icons, ThumbnailLoader& thumbnails, FileIcons& fileIcons);
	};
}
