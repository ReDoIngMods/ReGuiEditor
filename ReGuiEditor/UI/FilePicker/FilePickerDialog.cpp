#include "FilePickerDialog.hpp"

#include "ContentRowDelegate.hpp"
#include "FileIcons.hpp"

#include <Editor/Content/ContentBrowser.hpp>

#include <UI/Widgets/ConfirmDialog.hpp>
#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Widgets/ThumbnailLoader.hpp>

#include <QtCore/QDateTime>
#include <QtCore/QMetaObject>
#include <QtCore/QTimer>
#include <QtGui/QShortcut>
#include <QtWidgets/QMenu>
#include <QtCore/QDir>
#include <QtCore/QStandardPaths>
#include <QtWidgets/QButtonGroup>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QGuiApplication>
#include <QtGui/QPalette>
#include <QtGui/QPixmap>
#include <QtGui/QScreen>
#include <QtGui/QStandardItem>
#include <QtGui/QStandardItemModel>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <vector>

QString ui::FilePickerDialog::toQString(const std::filesystem::path& path) {
	return QString::fromStdWString(path.wstring());
}

std::filesystem::path ui::FilePickerDialog::toPath(const QString& text) {
	return std::filesystem::path(text.toStdWString());
}

QString ui::FilePickerDialog::formatFileSize(uint64_t size) {
	constexpr const char* suffixes[] = { "bytes", "KB", "MB", "GB", "TB" };

	int suffix = 0;
	double display = static_cast<double>(size);
	while (display >= 1024.0 && suffix < 4) {
		display /= 1024.0;
		++suffix;
	}

	return QString::fromStdString(suffix == 0 ? std::format("{} {}", size, suffixes[0]) : std::format("{:.2f} {}", display, suffixes[suffix]));
}

QString ui::FilePickerDialog::formatWriteTime(time_t writeTime) {
	if (writeTime == 0)
		return QStringLiteral("N/A");

	return QDateTime::fromSecsSinceEpoch(static_cast<qint64>(writeTime)).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

QPixmap ui::FilePickerDialog::makeThumbnailPixmap(const QImage& image) {
	const qreal ratio = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;

	QPixmap pixmap = QPixmap::fromImage(image).scaled(QSize(px(ContentRowDelegate::THUMBNAIL_WIDTH), px(ContentRowDelegate::THUMBNAIL_HEIGHT)) * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	pixmap.setDevicePixelRatio(ratio);
	return pixmap;
}

QStandardItem* ui::FilePickerDialog::makeHeaderItem(const QString& text) {
	QStandardItem* item = new QStandardItem(text.toUpper());
	item->setFlags(Qt::ItemIsEnabled);

	QFont font = item->font();
	font.setPixelSize(px(10));
	font.setBold(true);
	font.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
	item->setFont(font);
	item->setForeground(QApplication::palette().color(QPalette::Disabled, QPalette::Text));
	item->setSizeHint(QSize(0, px(HEADER_ROW_HEIGHT)));
	return item;
}

QStandardItem* ui::FilePickerDialog::makeNoteItem(const QString& text) {
	QStandardItem* item = new QStandardItem(text);
	item->setFlags(Qt::NoItemFlags);
	item->setSizeHint(QSize(0, px(HEADER_ROW_HEIGHT)));
	return item;
}

QStandardItem* ui::FilePickerDialog::makeFileCell(const QString& text, bool isDirectory) {
	QStandardItem* item = new QStandardItem(text);
	item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
	if (isDirectory)
		item->setData(true, ROLE_ENTRY_IS_DIRECTORY);

	return item;
}

ui::FilePickerDialog::FilePickerDialog(QWidget* parent, editor::ContentBrowser& browser, const editor::FilePickerRequest& request, IconCache& icons, ThumbnailLoader& thumbnails, FileIcons& fileIcons)
	: FramelessDialog(parent, icons), browser_(browser), thumbnails_(thumbnails), fileIcons_(fileIcons), pickerIcons_(icons) {
	for (const std::string& extension : request.extensions)
		this->extensions_.push_back(QString::fromStdString(extension).toLower());

	this->setWindowTitle(QString::fromStdString(request.title));
	this->setModal(true);
	this->setMinimumSize(624, 416);

	// Most of the main window, so the dialog fits whatever size the editor has; kept on the 8 px grid.
	// A picker opened from another dialog is sized by the main window, not by that dialog.
	QSize size(840, 552);
	if (parent) {
		QWidget* top = parent->window();
		while (top->parentWidget())
			top = top->parentWidget()->window();

		const QSize window = top->size();
		size = QSize(window.width() * 3 / 5, window.height() * 7 / 10);
		size = size.expandedTo(this->minimumSize()).boundedTo(window);
	}

	this->resize((size.width() / SPACE_2) * SPACE_2, (size.height() / SPACE_2) * SPACE_2);

	const QColor disabledText = QApplication::palette().color(QPalette::Disabled, QPalette::Text);
	const QColor iconTint = QApplication::palette().color(QPalette::ButtonText);

	this->upButton_ = new QToolButton(this);
	this->upButton_->setIcon(icons.icon(UP_ICON, px(NAV_ICON_SIZE), iconTint));
	this->upButton_->setToolTip(QStringLiteral("Up one folder"));
	this->upButton_->setIconSize(QSize(px(NAV_ICON_SIZE), px(NAV_ICON_SIZE)));
	fixSize(this->upButton_, NAV_BUTTON_SIZE, NAV_BUTTON_SIZE);

	QToolButton* refreshButton = new QToolButton(this);
	refreshButton->setIcon(icons.icon(REFRESH_ICON, px(NAV_ICON_SIZE), iconTint));
	refreshButton->setToolTip(QStringLiteral("Refresh"));
	refreshButton->setIconSize(QSize(px(NAV_ICON_SIZE), px(NAV_ICON_SIZE)));
	fixSize(refreshButton, NAV_BUTTON_SIZE, NAV_BUTTON_SIZE);

	this->newFolderButton_ = new QToolButton(this);
	this->newFolderButton_->setIcon(icons.icon(NEW_FOLDER_ICON, px(NAV_ICON_SIZE), iconTint));
	this->newFolderButton_->setToolTip(QStringLiteral("New folder"));
	this->newFolderButton_->setIconSize(QSize(px(NAV_ICON_SIZE), px(NAV_ICON_SIZE)));
	fixSize(this->newFolderButton_, NAV_BUTTON_SIZE, NAV_BUTTON_SIZE);

	this->deleteButton_ = new QToolButton(this);
	this->deleteButton_->setIcon(icons.icon(DELETE_ICON, px(NAV_ICON_SIZE), iconTint));
	this->deleteButton_->setToolTip(QStringLiteral("Delete the selected file or folder (to the Recycle Bin)"));
	this->deleteButton_->setIconSize(QSize(px(NAV_ICON_SIZE), px(NAV_ICON_SIZE)));
	fixSize(this->deleteButton_, NAV_BUTTON_SIZE, NAV_BUTTON_SIZE);

	this->pathEdit_ = new QLineEdit(this);
	this->pathEdit_->setPlaceholderText(QStringLiteral("Path, e.g. $GAME_DATA/Gui"));
	fixHeight(this->pathEdit_, CONTROL_HEIGHT);

	this->fileSearch_ = new QLineEdit(this);
	this->fileSearch_->setPlaceholderText(QStringLiteral("Search"));
	this->fileSearch_->setClearButtonEnabled(true);
	fixSize(this->fileSearch_, SEARCH_WIDTH, CONTROL_HEIGHT);

	QWidget* bar = new QWidget(this);
	bar->setObjectName(QStringLiteral("PickerBar"));
	bar->setAttribute(Qt::WA_StyledBackground, true);
	QHBoxLayout* barLayout = new QHBoxLayout(bar);
	barLayout->setContentsMargins(SPACE_2, SPACE_2, SPACE_2, SPACE_2);
	barLayout->setSpacing(SPACE_2);

	// Two views of the same picker: the mods and game directories, or the whole disk like a file explorer.
	if (this->browser_.canUseComputer()) {
		this->contentModeButton_ = new QToolButton(this);
		this->contentModeButton_->setText(QStringLiteral("Content"));
		this->contentModeButton_->setToolTip(QStringLiteral("Mods and game directories"));
		this->computerModeButton_ = new QToolButton(this);
		this->computerModeButton_->setText(QStringLiteral("Computer"));
		this->computerModeButton_->setToolTip(QStringLiteral("Files on this computer"));

		QButtonGroup* modes = new QButtonGroup(this);
		modes->setExclusive(true);
		for (QToolButton* button : { this->contentModeButton_, this->computerModeButton_ }) {
			button->setCheckable(true);
			button->setToolButtonStyle(Qt::ToolButtonTextOnly);
			fixHeight(button, NAV_BUTTON_SIZE);
			button->setMinimumWidth(px(72));
			modes->addButton(button);
			barLayout->addWidget(button);
		}

		(this->browser_.isComputerMode() ? this->computerModeButton_ : this->contentModeButton_)->setChecked(true);
		QObject::connect(this->computerModeButton_, &QToolButton::toggled, this, [this](bool checked) -> void { this->setComputerMode(checked); });
	}

	barLayout->addWidget(this->upButton_);
	barLayout->addWidget(refreshButton);
	barLayout->addWidget(this->newFolderButton_);
	barLayout->addWidget(this->deleteButton_);
	barLayout->addWidget(this->pathEdit_, 1);
	barLayout->addWidget(this->fileSearch_);

	this->modSearch_ = new QLineEdit(this);
	this->modSearch_->setPlaceholderText(QStringLiteral("Search mods"));
	this->modSearch_->setClearButtonEnabled(true);
	fixHeight(this->modSearch_, CONTROL_HEIGHT);

	this->modModel_ = new QStandardItemModel(this);
	this->modTree_ = new QTreeView(this);
	this->modTree_->setModel(this->modModel_);
	this->modTree_->setHeaderHidden(true);
	this->modTree_->setRootIsDecorated(false);
	this->modTree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	this->modTree_->setSelectionMode(QAbstractItemView::SingleSelection);
	this->modTree_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	this->modTree_->setIconSize(QSize(px(ContentRowDelegate::THUMBNAIL_WIDTH), px(ContentRowDelegate::THUMBNAIL_HEIGHT)));
	this->modTree_->setUniformRowHeights(false);
	this->modTree_->setTextElideMode(Qt::ElideRight);
	this->modTree_->setFrameShape(QFrame::NoFrame);
	this->modTree_->setItemDelegate(new ContentRowDelegate(this->modTree_));

	QWidget* navPane = new QWidget(this);
	navPane->setObjectName(QStringLiteral("PickerNav"));
	navPane->setAttribute(Qt::WA_StyledBackground, true);
	QVBoxLayout* navLayout = new QVBoxLayout(navPane);
	navLayout->setContentsMargins(SPACE_2, SPACE_2, SPACE_2, SPACE_2);
	navLayout->setSpacing(SPACE_2);
	navLayout->addWidget(this->modSearch_);
	navLayout->addWidget(this->modTree_, 1);

	this->fileModel_ = new QStandardItemModel(this);
	this->fileModel_->setHorizontalHeaderLabels({ QStringLiteral("Name"), QStringLiteral("Type"), QStringLiteral("Date modified"), QStringLiteral("Size") });

	this->fileTree_ = new QTreeView(this);
	this->fileTree_->setModel(this->fileModel_);
	this->fileTree_->setRootIsDecorated(false);
	this->fileTree_->setItemsExpandable(false);
	this->fileTree_->setAllColumnsShowFocus(true);
	this->fileTree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	this->fileTree_->setSelectionMode(QAbstractItemView::SingleSelection);
	this->fileTree_->setSelectionBehavior(QAbstractItemView::SelectRows);
	this->fileTree_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	this->fileTree_->setUniformRowHeights(true);
	this->fileTree_->setIconSize(QSize(px(FILE_ICON_SIZE), px(FILE_ICON_SIZE)));
	this->fileTree_->setFrameShape(QFrame::NoFrame);
	this->fileTree_->setContextMenuPolicy(Qt::CustomContextMenu);

	QHeaderView* header = this->fileTree_->header();
	header->setStretchLastSection(false);
	header->setSectionsMovable(false);
	header->setSectionResizeMode(NAME_COLUMN, QHeaderView::Stretch);
	for (const int column : { TYPE_COLUMN, MODIFIED_COLUMN, SIZE_COLUMN })
		header->setSectionResizeMode(column, QHeaderView::Interactive);
	header->resizeSection(MODIFIED_COLUMN, 150);
	header->resizeSection(TYPE_COLUMN, 140);
	header->resizeSection(SIZE_COLUMN, 80);
	header->moveSection(header->visualIndex(MODIFIED_COLUMN), 1);

	this->message_ = new QLabel(this);
	this->message_->setAlignment(Qt::AlignCenter);
	this->message_->setWordWrap(true);
	QPalette messagePalette = this->message_->palette();
	messagePalette.setColor(QPalette::WindowText, disabledText);
	this->message_->setPalette(messagePalette);

	this->filePages_ = new QStackedWidget(this);
	this->filePages_->addWidget(this->fileTree_);
	this->filePages_->addWidget(this->message_);

	QWidget* contentPane = new QWidget(this);
	contentPane->setObjectName(QStringLiteral("PickerContent"));
	contentPane->setAttribute(Qt::WA_StyledBackground, true);
	QVBoxLayout* contentLayout = new QVBoxLayout(contentPane);
	contentLayout->setContentsMargins(0, 0, 0, 0);
	contentLayout->addWidget(this->filePages_, 1);

	QSplitter* splitter = new QSplitter(Qt::Horizontal, this);
	splitter->setObjectName(QStringLiteral("PickerSplitter"));
	splitter->addWidget(navPane);
	splitter->addWidget(contentPane);
	splitter->setChildrenCollapsible(false);
	splitter->setHandleWidth(1);
	splitter->setStretchFactor(0, 0);
	splitter->setStretchFactor(1, 1);
	splitter->setSizes({ 256, 584 });

	this->fileName_ = new QLineEdit(this);
	this->fileName_->setPlaceholderText(QStringLiteral("Select a file from the list"));
	fixHeight(this->fileName_, CONTROL_HEIGHT);

	QPushButton* openButton = new QPushButton(request.confirmText.empty() ? QStringLiteral("Open") : QString::fromStdString(request.confirmText), this);
	QPushButton* cancelButton = new QPushButton(QStringLiteral("Cancel"), this);
	// Enter in a text field must not press a default button; each field decides what Enter means.
	openButton->setAutoDefault(false);
	cancelButton->setAutoDefault(false);
	for (QPushButton* button : { openButton, cancelButton })
		fixSize(button, BUTTON_WIDTH, CONTROL_HEIGHT);

	this->buttons_ = new QDialogButtonBox(this);
	this->buttons_->addButton(openButton, QDialogButtonBox::AcceptRole);
	this->buttons_->addButton(cancelButton, QDialogButtonBox::RejectRole);
	this->buttons_->setCenterButtons(false);
	this->buttons_->layout()->setContentsMargins(0, 0, 0, 0);
	this->buttons_->layout()->setSpacing(SPACE_2);

	QWidget* footer = new QWidget(this);
	footer->setObjectName(QStringLiteral("PickerFooter"));
	footer->setAttribute(Qt::WA_StyledBackground, true);
	QHBoxLayout* footerLayout = new QHBoxLayout(footer);
	footerLayout->setContentsMargins(SPACE_2, SPACE_2, SPACE_2, SPACE_2);
	footerLayout->setSpacing(SPACE_2);
	footerLayout->addWidget(new QLabel(QStringLiteral("File name:"), this));
	footerLayout->addWidget(this->fileName_, 1);
	footerLayout->addWidget(this->buttons_);

	QVBoxLayout* layout = new QVBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(bar);
	layout->addWidget(splitter, 1);
	layout->addWidget(footer);

	QObject::connect(this->modSearch_, &QLineEdit::textChanged, this, [this]() {
		this->rebuildMods();
	});
	// Arrow keys browse: moving to another mod opens it. Clicking the current mod again returns to its root.
	QObject::connect(this->modTree_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current) -> void {
		const QString contentPath = current.data(ContentRowDelegate::ROLE_CONTENT_PATH).toString();
		if (!this->isSyncing_ && !this->browser_.isComputerMode() && !contentPath.isEmpty() && toPath(contentPath) != this->browser_.getSelectedContentPath())
			this->onModClicked(current);
	});
	QObject::connect(this->modTree_, &QTreeView::clicked, this, [this](const QModelIndex& index) -> void {
		if (this->browser_.isComputerMode() || !this->browser_.getCurrentPath().empty())
			this->onModClicked(index);
	});

	QObject::connect(this->upButton_, &QToolButton::clicked, this, [this]() {
		this->browser_.navigateUp();
		this->syncAll();
	});
	QObject::connect(refreshButton, &QToolButton::clicked, this, [this]() {
		this->browser_.refresh();
		this->syncAll();
	});
	QObject::connect(this->pathEdit_, &QLineEdit::returnPressed, this, [this]() {
		this->browser_.submitPath(this->pathEdit_->text().toStdString());
		this->syncAll();
	});
	QObject::connect(this->fileSearch_, &QLineEdit::textChanged, this, [this]() {
		this->rebuildFiles();
	});

	QObject::connect(this->newFolderButton_, &QToolButton::clicked, this, [this]() -> void { this->createFolder(); });
	QObject::connect(this->deleteButton_, &QToolButton::clicked, this, [this]() -> void { this->deleteSelected(); });

	// Delete and F2 work in the list, like in a file explorer.
	QShortcut* deleteKey = new QShortcut(QKeySequence(Qt::Key_Delete), this->fileTree_, nullptr, nullptr, Qt::WidgetShortcut);
	QObject::connect(deleteKey, &QShortcut::activated, this, [this]() -> void { this->deleteSelected(); });
	QShortcut* renameKey = new QShortcut(QKeySequence(Qt::Key_F2), this->fileTree_, nullptr, nullptr, Qt::WidgetShortcut);
	QObject::connect(renameKey, &QShortcut::activated, this, [this]() -> void { this->startRename(); });

	QObject::connect(this->fileTree_, &QWidget::customContextMenuRequested, this, [this](const QPoint& point) -> void {
		const QModelIndex index = this->fileTree_->indexAt(point);
		if (index.isValid())
			this->onFileClicked(index);

		const bool canModify = this->browser_.canModify();
		const bool hasEntry = canModify && !this->browser_.getHighlightedFile().empty();
		QMenu menu(this);
		menu.addAction(QStringLiteral("New folder"), this, [this]() -> void { this->createFolder(); })->setEnabled(canModify);
		menu.addAction(QStringLiteral("Rename"), QKeySequence(Qt::Key_F2), this, [this]() -> void { this->startRename(); })->setEnabled(hasEntry);
		menu.addAction(QStringLiteral("Delete"), QKeySequence(Qt::Key_Delete), this, [this]() -> void { this->deleteSelected(); })->setEnabled(hasEntry);
		menu.exec(this->fileTree_->viewport()->mapToGlobal(point));
	});

	// The name column was edited in place (a new folder, or Rename).
	QObject::connect(this->fileModel_, &QStandardItemModel::itemChanged, this, [this](QStandardItem* item) -> void {
		if (this->isSyncing_ || item->column() != NAME_COLUMN)
			return;

		const std::string from = item->data(ROLE_ENTRY_NAME).toString().toStdString();
		const std::string to = item->text().toStdString();
		std::string error;
		const bool renamed = this->browser_.renameEntry(from, to, error);

		// The model is rebuilt from the folder either way, so a refused name goes back to the old one.
		QMetaObject::invokeMethod(this, [this, renamed, error]() -> void {
			this->syncAll();
			if (!renamed)
				this->showError(QString::fromStdString(error));
		}, Qt::QueuedConnection);
	});

	QObject::connect(this->fileTree_, &QTreeView::clicked, this, &FilePickerDialog::onFileClicked);
	QObject::connect(this->fileTree_, &QTreeView::doubleClicked, this, &FilePickerDialog::onFileActivated);

	QObject::connect(this->fileName_, &QLineEdit::textEdited, this, [this](const QString& text) {
		this->browser_.setFileName(text.toStdString());
		this->syncFileSelection();
		this->syncFooter();
	});
	QObject::connect(this->fileName_, &QLineEdit::returnPressed, this, &FilePickerDialog::tryAccept);

	QObject::connect(openButton, &QPushButton::clicked, this, &FilePickerDialog::tryAccept);
	QObject::connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);

	QObject::connect(&this->thumbnails_, &ThumbnailLoader::onThumbnailReady, this, &FilePickerDialog::applyThumbnail);

	// New mods in the mods folder (hot reloaded) show up while the dialog is open.
	this->seenModsRevision_ = this->browser_.getModsRevision();
	QTimer* modsTimer = new QTimer(this);
	QObject::connect(modsTimer, &QTimer::timeout, this, [this]() -> void {
		if (this->browser_.getModsRevision() == this->seenModsRevision_)
			return;

		this->seenModsRevision_ = this->browser_.getModsRevision();
		this->rebuildMods();
	});
	modsTimer->start(MODS_REFRESH_MILLISECONDS);

	this->rebuildMods();
	this->syncAll();
}

void ui::FilePickerDialog::setComputerMode(bool enabled) {
	if (this->isSyncing_ || enabled == this->browser_.isComputerMode())
		return;

	QString start = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
	if (start.isEmpty() || !QDir(start).exists())
		start = QDir::homePath();

	this->browser_.setComputerMode(enabled, toPath(start));
	this->modSearch_->setVisible(!enabled);
	this->pathEdit_->setPlaceholderText(enabled ? QStringLiteral("Path, e.g. C:/Videos") : QStringLiteral("Path, e.g. $GAME_DATA/Gui"));
	this->rebuildMods();
	this->syncAll();
}

// The left side of the Computer mode: the folders people go to first, and the drives.
void ui::FilePickerDialog::rebuildPlaces() {
	const bool wasSyncing = this->isSyncing_;
	this->isSyncing_ = true;

	this->modModel_->clear();
	const QIcon folderIcon = this->fileIcons_.folder(px(ContentRowDelegate::DIRECTORY_ICON_SIZE));

	const auto addPlace = [&](const QString& name, const QString& path) -> void {
		QStandardItem* item = new QStandardItem(name);
		item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
		item->setIcon(folderIcon);
		item->setToolTip(path);
		item->setData(path, ContentRowDelegate::ROLE_CONTENT_PATH);
		this->modModel_->appendRow(item);
	};

	this->modModel_->appendRow(makeHeaderItem(QStringLiteral("Places")));
	addPlace(QStringLiteral("This PC"), DRIVES_PLACE);
	const std::pair<const char*, QStandardPaths::StandardLocation> places[] = {
		{ "Desktop", QStandardPaths::DesktopLocation },
		{ "Documents", QStandardPaths::DocumentsLocation },
		{ "Downloads", QStandardPaths::DownloadLocation },
		{ "Videos", QStandardPaths::MoviesLocation },
		{ "Pictures", QStandardPaths::PicturesLocation },
		{ "Music", QStandardPaths::MusicLocation },
	};
	addPlace(QStringLiteral("Home"), QDir::homePath());
	for (const auto& [name, location] : places) {
		const QString path = QStandardPaths::writableLocation(location);
		if (!path.isEmpty() && QDir(path).exists())
			addPlace(QString::fromUtf8(name), path);
	}

	std::vector<platform::DirectoryEntry> drives;
	if (platform::FileSystem::listDrives(drives)) {
		this->modModel_->appendRow(makeHeaderItem(QStringLiteral("Drives")));
		for (const platform::DirectoryEntry& drive : drives)
			addPlace(QString::fromStdString(drive.name), QString::fromStdString(drive.name));
	}

	this->isSyncing_ = wasSyncing;
	this->syncContentSelection();
}

void ui::FilePickerDialog::rebuildMods() {
	if (this->browser_.isComputerMode()) {
		this->rebuildPlaces();
		return;
	}

	const std::string query = this->modSearch_->text().toStdString();
	const bool hasQuery = !query.empty();

	const bool wasSyncing = this->isSyncing_;
	this->isSyncing_ = true;

	this->modModel_->clear();

	const std::vector<const editor::GameDirectory*> directories = this->browser_.getVisibleGameDirectories(query);
	if (!directories.empty()) {
		this->modModel_->appendRow(makeHeaderItem(QStringLiteral("Game Directories")));

		const QIcon folderIcon = this->fileIcons_.folder(px(ContentRowDelegate::DIRECTORY_ICON_SIZE));
		for (const editor::GameDirectory* directory : directories) {
			QStandardItem* item = new QStandardItem(QString::fromUtf8(directory->name));
			item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
			item->setIcon(folderIcon);
			item->setToolTip(QString::fromUtf8(directory->contentPath));
			item->setData(QString::fromUtf8(directory->contentPath), ContentRowDelegate::ROLE_CONTENT_PATH);
			this->modModel_->appendRow(item);
		}
	}

	for (const bool local : { true, false }) {
		const std::vector<std::shared_ptr<platform::UgcMod>> mods = this->browser_.getVisibleMods(local, query);
		this->modModel_->appendRow(makeHeaderItem(QStringLiteral("%1  \u00B7  %2").arg(local ? QStringLiteral("Local Mods") : QStringLiteral("Workshop Mods")).arg(mods.size())));

		if (mods.empty()) {
			this->modModel_->appendRow(makeNoteItem(hasQuery ? QStringLiteral("No mods match the search.") : QStringLiteral("No mods found.")));
			continue;
		}

		for (const std::shared_ptr<platform::UgcMod>& mod : mods) {
			QStandardItem* item = new QStandardItem(QString::fromStdString(mod->getName()));
			item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
			item->setData(toQString(mod->getContentPath()), ContentRowDelegate::ROLE_CONTENT_PATH);
			item->setData(QString::fromStdString(std::format("{}", platform::ugcModTypeToString(mod->getType()))), ContentRowDelegate::ROLE_SUBTITLE);
			item->setData(mod->isOutdated(), ContentRowDelegate::ROLE_OUTDATED);

			QString tooltip = std::format("Type: {}\nVersion: {} ({})\nPublished: {}\nContent Path: {}\nFile ID: {}\nLocal ID: {}",
				platform::ugcModTypeToString(mod->getType()),
				platform::ugcModVersionToString(mod->getVersion()), static_cast<int>(mod->getVersion()),
				mod->getFileId() == 0 ? "No" : "Yes",
				mod->getContentPath().string(),
				mod->getFileId(),
				mod->getLocalId().toString()).c_str();
			if (mod->isOutdated())
				tooltip = QStringLiteral("Status: Outdated\n") + tooltip;
			item->setToolTip(tooltip);

			const QString thumbnailPath = mod->getThumbnailPath().empty() ? QString() : toQString(mod->getThumbnailPath());
			item->setData(thumbnailPath, ROLE_THUMBNAIL_PATH);

			QImage image = thumbnailPath.isEmpty() ? this->thumbnails_.placeholder() : this->thumbnails_.cached(thumbnailPath);
			if (image.isNull()) {
				image = this->thumbnails_.placeholder();
				this->thumbnails_.request(thumbnailPath);
			}

			if (!image.isNull())
				item->setIcon(QIcon(makeThumbnailPixmap(image)));

			this->modModel_->appendRow(item);
		}
	}

	this->isSyncing_ = wasSyncing;
	this->syncContentSelection();
}

void ui::FilePickerDialog::syncContentSelection() {
	const QString selected = this->browser_.isComputerMode() ? QString() : toQString(this->browser_.getSelectedContentPath());

	const bool wasSyncing = this->isSyncing_;
	this->isSyncing_ = true;

	this->modTree_->selectionModel()->clearSelection();
	if (!selected.isEmpty()) {
		for (int row = 0; row < this->modModel_->rowCount(); ++row) {
			const QStandardItem* item = this->modModel_->item(row);
			if (item->data(ContentRowDelegate::ROLE_CONTENT_PATH).toString() == selected) {
				this->modTree_->setCurrentIndex(item->index());
				break;
			}
		}
	}

	this->isSyncing_ = wasSyncing;
}

void ui::FilePickerDialog::rebuildFiles() {
	const std::vector<platform::DirectoryEntry>& entries = this->browser_.getEntries();
	std::vector<size_t> visible = this->browser_.getVisibleEntryOrder(this->fileSearch_->text().toStdString());
	if (!this->extensions_.empty()) {
		std::erase_if(visible, [&](size_t index) -> bool {
			if (entries[index].isDirectory)
				return false;

			const QString name = QString::fromStdString(entries[index].name).toLower();
			return std::none_of(this->extensions_.begin(), this->extensions_.end(), [&](const QString& extension) -> bool { return name.endsWith(extension); });
		});
	}

	const bool wasSyncing = this->isSyncing_;
	this->isSyncing_ = true;

	this->fileModel_->removeRows(0, this->fileModel_->rowCount());

	const QColor disabledText = QApplication::palette().color(QPalette::Disabled, QPalette::Text);
	const QIcon folderIcon = this->fileIcons_.folder(px(FILE_ICON_SIZE));

	for (const size_t index : visible) {
		const platform::DirectoryEntry& entry = entries[index];

		QStandardItem* name = makeFileCell(QString::fromStdString(entry.name), entry.isDirectory);
		name->setData(QString::fromStdString(entry.name), ROLE_ENTRY_NAME);
		name->setIcon(entry.isDirectory ? folderIcon : this->fileIcons_.file(entry.name, px(FILE_ICON_SIZE)));

		QStandardItem* type = makeFileCell(QString::fromStdString(entry.typeName), entry.isDirectory);
		QStandardItem* modified = makeFileCell(formatWriteTime(entry.writeTime), entry.isDirectory);
		QStandardItem* size = makeFileCell(entry.isDirectory ? QString() : formatFileSize(entry.fileSize), entry.isDirectory);
		size->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

		for (QStandardItem* cell : { type, modified, size })
			cell->setForeground(disabledText);

		this->fileModel_->appendRow({ name, type, modified, size });
	}

	// What the list says instead of the files.
	QString message;
	if (!this->browser_.getPathMessage().empty())
		message = QString::fromStdString(this->browser_.getPathMessage());
	else if (this->browser_.getSelectedContentPath().empty())
		message = QStringLiteral("Pick a game directory or mod on the left to browse its files.");
	else if (this->browser_.isComputerMode() && !this->browser_.isListingValid())
		message = QStringLiteral("Failed to open this folder.");
	else if (!this->browser_.isListingValid())
		message = QStringLiteral("Failed to list files and directories.");
	else if (visible.empty())
		message = entries.empty() ? QStringLiteral("This folder is empty.") : QStringLiteral("No files match the search query.");

	this->message_->setText(message);
	this->filePages_->setCurrentWidget(message.isEmpty() ? static_cast<QWidget*>(this->fileTree_) : static_cast<QWidget*>(this->message_));

	this->isSyncing_ = wasSyncing;
	this->syncFileSelection();
}

void ui::FilePickerDialog::syncFileSelection() {
	const QString highlighted = QString::fromStdString(this->browser_.getHighlightedFile());

	const bool wasSyncing = this->isSyncing_;
	this->isSyncing_ = true;

	this->fileTree_->selectionModel()->clearSelection();
	if (!highlighted.isEmpty()) {
		for (int row = 0; row < this->fileModel_->rowCount(); ++row) {
			const QStandardItem* item = this->fileModel_->item(row, NAME_COLUMN);
			if (item->data(ROLE_ENTRY_NAME).toString() == highlighted) {
				this->fileTree_->setCurrentIndex(item->index());
				break;
			}
		}
	}

	this->isSyncing_ = wasSyncing;
}

void ui::FilePickerDialog::syncPath() {
	const QString displayed = toQString(this->browser_.getDisplayedPath());
	if (this->pathEdit_->text() != displayed)
		this->pathEdit_->setText(displayed);

	this->upButton_->setEnabled(!this->browser_.getCurrentPath().empty());
	this->pathEdit_->setPlaceholderText(this->browser_.isComputerMode() ? QStringLiteral("Path, e.g. C:/Videos") : QStringLiteral("Path, e.g. $GAME_DATA/Gui"));
	this->modSearch_->setVisible(!this->browser_.isComputerMode());
}

void ui::FilePickerDialog::showError(const QString& message) {
	(void)ConfirmDialog::ask(this, this->pickerIcons_, QStringLiteral("File picker"), message, WARNING_ICON, { { QStringLiteral("OK"), true } });
}

// Opens the cell of the highlighted entry for typing, like Rename in a file explorer.
void ui::FilePickerDialog::startRename() {
	if (!this->browser_.canModify() || this->browser_.getHighlightedFile().empty())
		return;

	const QString highlighted = QString::fromStdString(this->browser_.getHighlightedFile());
	for (int row = 0; row < this->fileModel_->rowCount(); ++row) {
		QStandardItem* item = this->fileModel_->item(row, NAME_COLUMN);
		if (item->data(ROLE_ENTRY_NAME).toString() != highlighted)
			continue;

		const bool wasSyncing = this->isSyncing_;
		this->isSyncing_ = true;
		item->setFlags(item->flags() | Qt::ItemIsEditable);
		this->isSyncing_ = wasSyncing;

		this->fileTree_->setCurrentIndex(item->index());
		this->fileTree_->scrollTo(item->index());
		this->fileTree_->edit(item->index());
		return;
	}
}

void ui::FilePickerDialog::createFolder() {
	std::string error;
	if (!this->browser_.createFolder(error)) {
		this->showError(QString::fromStdString(error));
		return;
	}

	this->syncAll();
	this->startRename();
}

void ui::FilePickerDialog::deleteSelected() {
	const std::string name = this->browser_.getHighlightedFile();
	if (!this->browser_.canModify() || name.empty())
		return;

	const QString message = QStringLiteral("Move \"%1\" to the Recycle Bin?").arg(QString::fromStdString(name));
	if (ConfirmDialog::ask(this, this->pickerIcons_, QStringLiteral("Delete"), message, WARNING_ICON, { { QStringLiteral("Delete"), false }, { QStringLiteral("Cancel"), true } }) != 0)
		return;

	std::string error;
	if (!this->browser_.deleteEntry(name, error))
		this->showError(QString::fromStdString(error));

	this->syncAll();
}

void ui::FilePickerDialog::syncFooter() {
	this->newFolderButton_->setEnabled(this->browser_.canModify());
	this->deleteButton_->setEnabled(this->browser_.canModify() && !this->browser_.getHighlightedFile().empty());

	const QString selected = QString::fromStdString(this->browser_.getSelectedFile());
	if (this->fileName_->text() != selected)
		this->fileName_->setText(selected);

	for (QAbstractButton* button : this->buttons_->buttons()) {
		if (this->buttons_->buttonRole(button) == QDialogButtonBox::AcceptRole)
			button->setEnabled(this->browser_.canConfirm());
	}
}

void ui::FilePickerDialog::syncAll() {
	this->syncPath();
	this->rebuildFiles();
	this->syncContentSelection();
	this->syncFooter();
}

void ui::FilePickerDialog::applyThumbnail(const QString& path, const QImage& image) {
	if (image.isNull())
		return;

	const QIcon icon(makeThumbnailPixmap(image));
	for (int row = 0; row < this->modModel_->rowCount(); ++row) {
		QStandardItem* item = this->modModel_->item(row);
		if (item->data(ROLE_THUMBNAIL_PATH).toString() == path)
			item->setIcon(icon);
	}
}

void ui::FilePickerDialog::onModClicked(const QModelIndex& index) {
	if (this->isSyncing_)
		return;

	const QString contentPath = index.data(ContentRowDelegate::ROLE_CONTENT_PATH).toString();
	if (contentPath.isEmpty())
		return;

	if (this->browser_.isComputerMode())
		this->browser_.selectDiskFolder(contentPath == DRIVES_PLACE ? std::filesystem::path() : toPath(contentPath));
	else
		this->browser_.selectContent(toPath(contentPath));

	this->syncAll();
}

void ui::FilePickerDialog::onFileClicked(const QModelIndex& index) {
	if (this->isSyncing_)
		return;

	const QStandardItem* item = this->fileModel_->item(index.row(), NAME_COLUMN);
	if (!item)
		return;

	this->browser_.selectFile(item->data(ROLE_ENTRY_NAME).toString().toStdString(), item->data(ROLE_ENTRY_IS_DIRECTORY).toBool());
	this->syncFileSelection();
	this->syncFooter();
}

void ui::FilePickerDialog::onFileActivated(const QModelIndex& index) {
	const QStandardItem* item = this->fileModel_->item(index.row(), NAME_COLUMN);
	if (!item)
		return;

	const std::string name = item->data(ROLE_ENTRY_NAME).toString().toStdString();
	if (item->data(ROLE_ENTRY_IS_DIRECTORY).toBool()) {
		// The model is rebuilt, so wait until the view is done with this event.
		QMetaObject::invokeMethod(this, [this, name]() {
			this->browser_.enterDirectory(name);
			this->syncAll();
		}, Qt::QueuedConnection);
		return;
	}

	this->browser_.selectFile(name, false);
	this->tryAccept();
}

void ui::FilePickerDialog::tryAccept() {
	if (this->browser_.canConfirm())
		this->accept();
}

std::optional<editor::FilePickerResult> ui::FilePickerDialog::pick(QWidget* parent, editor::ContentBrowser& browser, const editor::FilePickerRequest& request, IconCache& icons, ThumbnailLoader& thumbnails, FileIcons& fileIcons) {
	browser.reset(request.defaultContentPath, request.defaultPath, request.allowDirectorySelection, request.isSaving, request.allowComputer);
	if (!request.defaultFileName.empty())
		browser.setFileName(request.defaultFileName);

	FilePickerDialog dialog(parent, browser, request, icons, thumbnails, fileIcons);
	if (dialog.exec() != QDialog::Accepted || !browser.canConfirm())
		return std::nullopt;

	if (!request.defaultExtension.empty() && std::filesystem::path(browser.getSelectedFile()).extension().empty())
		browser.setFileName(browser.getSelectedFile() + request.defaultExtension);

	return browser.getResult();
}
