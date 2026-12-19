#include "StartScreenDialog.hpp"

#include <Editor/Files/LayoutFiles.hpp>
#include <Editor/Files/LayoutPreviews.hpp>
#include <Editor/Files/RecentFiles.hpp>

#include <Platform/Config/Config.hpp>
#include <Platform/FileSystem/FileSystem.hpp>

#include <Scripting/Api/ApiRegistry.hpp>

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/ThumbnailLoader.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Workbench/Splash.hpp>

#include <QtCore/QEvent>
#include <QtCore/QFileInfo>
#include <QtCore/QSignalBlocker>
#include <QtGui/QColor>
#include <QtGui/QFontMetrics>
#include <QtGui/QImage>
#include <QtGui/QPixmap>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStyle>
#include <QtWidgets/QVBoxLayout>

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

ui::StartScreenDialog::StartScreenDialog(QWidget* parent, IconCache& icons, ThumbnailLoader& thumbnails, platform::FileSystem& fileSystem, platform::Config& config, const editor::RecentFiles& recentFiles) :
	ui::FramelessDialog(parent, icons),
	icons_(icons),
	thumbnails_(thumbnails),
	fileSystem_(fileSystem),
	config_(config),
	recentFiles_(recentFiles) {

	this->setObjectName("StartScreenDialog");
	this->body()->setObjectName("StartScreenBody");
	this->setWindowTitle("Welcome");
	fixSize(this, DIALOG_WIDTH, DIALOG_HEIGHT);
	this->resize(px(DIALOG_WIDTH), px(DIALOG_HEIGHT));

	// The left column: the logo, the version, what to do and the links.
	QWidget* side = new QWidget(this->body());
	side->setObjectName("StartSide");
	fixWidth(side, SIDE_WIDTH);

	QLabel* logo = new QLabel(side);
	logo->setPixmap(loadLogo(fileSystem, px(LOGO_WIDTH)));
	logo->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

	QLabel* version = new QLabel(QString("Version %1").arg(scripting::EDITOR_VERSION), side);
	version->setObjectName("StartVersion");

	// Enter belongs to the list of recent layouts; only without one is it the button for a new layout (see refresh()).
	QPushButton* newLayout = new QPushButton("New Layout", side);
	newLayout->setObjectName("StartPrimary");
	this->newLayout_ = newLayout;
	QPushButton* fromTemplate = new QPushButton("New from Template...", side);
	QPushButton* openLayout = new QPushButton("Open Layout...", side);
	QPushButton* settings = new QPushButton("Settings...", side);
	for (QPushButton* button : { newLayout, fromTemplate, openLayout, settings })
		button->setAutoDefault(false);

	QLabel* links = new QLabel(QString("<a href=\"%1\">GitHub</a> &nbsp;&middot;&nbsp; <a href=\"%2\">Report a problem</a>").arg(REPOSITORY_URL, ISSUES_URL), side);
	links->setObjectName("StartLinks");
	links->setOpenExternalLinks(true);

	QCheckBox* showOnStartup = new QCheckBox("Show this screen on startup", side);
	this->showOnStartup_ = showOnStartup;

	QVBoxLayout* sideLayout = new QVBoxLayout(side);
	sideLayout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_4);
	sideLayout->setSpacing(SPACE_2);
	sideLayout->addWidget(logo);
	sideLayout->addWidget(version);
	sideLayout->addSpacing(SPACE_4);
	sideLayout->addWidget(newLayout);
	sideLayout->addWidget(fromTemplate);
	sideLayout->addWidget(openLayout);
	sideLayout->addWidget(settings);
	sideLayout->addStretch(1);
	sideLayout->addWidget(links);
	sideLayout->addWidget(showOnStartup);

	// The right column: a switch between the recent layouts and the templates, and the list of the one that is shown.
	QWidget* main = new QWidget(this->body());

	this->recentTab_ = new QPushButton("Recent Layouts", main);
	this->templateTab_ = new QPushButton("Templates", main);
	for (QPushButton* tab : { this->recentTab_, this->templateTab_ }) {
		tab->setObjectName("StartTab");
		tab->setCheckable(true);
		tab->setAutoDefault(false);
		tab->setFocusPolicy(Qt::NoFocus);
	}

	QHBoxLayout* tabs = new QHBoxLayout();
	tabs->setSpacing(SPACE_4);
	tabs->addWidget(this->recentTab_);
	tabs->addWidget(this->templateTab_);
	tabs->addStretch(1);

	const auto makeList = [main](const char* name) -> QListWidget* {
		QListWidget* list = new QListWidget(main);
		list->setObjectName(name);
		list->setFocusPolicy(Qt::StrongFocus);
		list->setSelectionMode(QAbstractItemView::SingleSelection);
		list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
		return list;
	};
	const auto makeEmpty = [main](const QString& text) -> QLabel* {
		QLabel* label = new QLabel(text, main);
		label->setObjectName("StartEmpty");
		label->setAlignment(Qt::AlignCenter);
		return label;
	};

	this->recent_ = makeList("StartRecent");
	this->emptyRecent_ = makeEmpty("No recent layouts yet.\nCreate a new one, or open an existing .regui file.");
	this->templates_ = makeList("StartRecent");
	this->emptyTemplates_ = makeEmpty("There are no templates.");

	// Each page holds its list and the message for when the list is empty; only one of the two is shown.
	this->pages_ = new QStackedWidget(main);
	for (const auto& [list, empty] : { std::pair<QListWidget*, QLabel*>{ this->recent_, this->emptyRecent_ }, std::pair<QListWidget*, QLabel*>{ this->templates_, this->emptyTemplates_ } }) {
		QWidget* page = new QWidget(this->pages_);
		QVBoxLayout* pageLayout = new QVBoxLayout(page);
		pageLayout->setContentsMargins(0, 0, 0, 0);
		list->setParent(page);
		empty->setParent(page);
		pageLayout->addWidget(list, 1);
		pageLayout->addWidget(empty, 1);
		this->pages_->addWidget(page);
	}

	QVBoxLayout* mainLayout = new QVBoxLayout(main);
	mainLayout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_4);
	mainLayout->setSpacing(SPACE_2);
	mainLayout->addLayout(tabs);
	mainLayout->addWidget(this->pages_, 1);

	QHBoxLayout* layout = new QHBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(side);
	layout->addWidget(main, 1);

	// Each choice closes the screen first, so that what it opens is not under the dimmed window.
	QObject::connect(newLayout, &QPushButton::clicked, this, [this]() -> void {
		this->accept();
		Q_EMIT this->onNewRequested();
	});
	QObject::connect(openLayout, &QPushButton::clicked, this, [this]() -> void {
		this->accept();
		Q_EMIT this->onOpenRequested();
	});
	QObject::connect(settings, &QPushButton::clicked, this, [this]() -> void {
		this->accept();
		Q_EMIT this->onSettingsRequested();
	});
	QObject::connect(&this->thumbnails_, &ThumbnailLoader::onThumbnailReady, this, &StartScreenDialog::pictureReady);

	QObject::connect(fromTemplate, &QPushButton::clicked, this, [this]() -> void { this->showPage(TEMPLATE_PAGE); });
	QObject::connect(this->recentTab_, &QPushButton::clicked, this, [this]() -> void { this->showPage(RECENT_PAGE); });
	QObject::connect(this->templateTab_, &QPushButton::clicked, this, [this]() -> void { this->showPage(TEMPLATE_PAGE); });
	QObject::connect(this->recent_, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) -> void {
		const QString path = item->data(PATH_ROLE).toString();
		this->accept();
		Q_EMIT this->onRecentRequested(path);
	});
	for (QListWidget* list : { this->recent_, this->templates_ })
		QObject::connect(list, &QListWidget::currentItemChanged, this, [list]() -> void { markPicked(*list); });

	QObject::connect(this->templates_, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) -> void {
		const QString path = item->data(PATH_ROLE).toString();
		this->accept();
		Q_EMIT this->onTemplateRequested(path);
	});
	QObject::connect(showOnStartup, &QCheckBox::toggled, this, [this](bool checked) -> void {
		this->config_.edit().showStartScreen = checked;
		(void)this->config_.save();
	});

	if (parent)
		parent->installEventFilter(this);
}

void ui::StartScreenDialog::centerOnParent() {
	if (const QWidget* window = this->parentWidget())
		this->move(window->geometry().center() - QPoint(this->width() / 2, this->height() / 2));
}

void ui::StartScreenDialog::showEvent(QShowEvent* event) {
	FramelessDialog::showEvent(event);
	this->centerOnParent();
}

bool ui::StartScreenDialog::eventFilter(QObject* watched, QEvent* event) {
	if (watched == this->parentWidget() && this->isVisible() && (event->type() == QEvent::Move || event->type() == QEvent::Resize))
		this->centerOnParent();

	return FramelessDialog::eventFilter(watched, event);
}

void ui::StartScreenDialog::markPicked(QListWidget& list) {
	for (int row = 0; row < list.count(); ++row) {
		QWidget* widget = list.itemWidget(list.item(row));
		if (!widget)
			continue;

		const bool isPicked = list.item(row) == list.currentItem();
		for (QLabel* label : widget->findChildren<QLabel*>("StartRecentPath")) {
			label->setProperty("picked", isPicked);
			label->style()->unpolish(label);
			label->style()->polish(label);
		}
	}
}

void ui::StartScreenDialog::showPage(int page) {
	this->pages_->setCurrentIndex(page);
	this->recentTab_->setChecked(page == RECENT_PAGE);
	this->templateTab_->setChecked(page == TEMPLATE_PAGE);

	// Enter opens what is selected; with nothing to choose from it is the button for a new layout.
	QListWidget* list = page == RECENT_PAGE ? this->recent_ : this->templates_;
	const bool hasRows = list->count() > 0;
	this->newLayout_->setDefault(!hasRows);
	(hasRows ? static_cast<QWidget*>(list) : static_cast<QWidget*>(this->newLayout_))->setFocus();
}

void ui::StartScreenDialog::addRow(QListWidget& list, const QString& icon, const QString& title, const QString& detail, const QString& path, const QString& toolTip, Qt::TextElideMode elide, const std::string& picturePath) {
	const QFontMetrics metrics(list.font());
	const int textWidth = px(DIALOG_WIDTH - SIDE_WIDTH - SPACE_4 * 4 - THUMBNAIL_WIDTH - SPACE_3 * 3);

	QLabel* name = new QLabel(QString(title).replace('&', "&&"));
	name->setObjectName("StartRecentName");

	QLabel* second = new QLabel(metrics.elidedText(detail, elide, textWidth).replace('&', "&&"));
	second->setObjectName("StartRecentPath");

	// The row is the list's: a click on the labels is a click on the row.
	QWidget* row = new QWidget();
	row->setAttribute(Qt::WA_TransparentForMouseEvents);
	QHBoxLayout* rowLayout = new QHBoxLayout(row);
	rowLayout->setContentsMargins(SPACE_3, SPACE_1, SPACE_3, SPACE_1);
	rowLayout->setSpacing(SPACE_3);

	// The box of the picture. Until there is one (or when there never is), it holds the icon of the format.
	QLabel* box = new QLabel(row);
	box->setObjectName("StartThumbnail");
	box->setAlignment(Qt::AlignCenter);
	fixSize(box, THUMBNAIL_WIDTH, THUMBNAIL_HEIGHT);
	// Drawn at the size it is shown at, from icons made on a grid of that size: a 16 px icon stretched to 32 px is blurry.
	box->setPixmap(this->icons_.icon(icon.toStdString(), px(ICON_SIZE), QColor(ICON_COLOUR)).pixmap(px(ICON_SIZE)));
	rowLayout->addWidget(box);

	if (!picturePath.empty() && this->fileSystem_.exists(picturePath)) {
		const QString key = QString::fromStdString(picturePath);
		const QImage cached = this->thumbnails_.cached(key);
		if (!cached.isNull()) {
			this->setPicture(*box, cached);
		} else {
			this->pendingPictures_.insert(key, box);
			this->thumbnails_.request(key);
		}
	}

	QVBoxLayout* texts = new QVBoxLayout();
	texts->setContentsMargins(0, 0, 0, 0);
	texts->setSpacing(0);
	texts->addWidget(name);
	texts->addWidget(second);
	rowLayout->addLayout(texts, 1);

	QListWidgetItem* item = new QListWidgetItem(&list);
	item->setData(PATH_ROLE, path);
	item->setToolTip(toolTip);
	item->setSizeHint(QSize(0, px(ROW_HEIGHT)));
	list.setItemWidget(item, row);
}

void ui::StartScreenDialog::setPicture(QLabel& box, const QImage& image) const {
	const qreal ratio = box.devicePixelRatioF();
	const QSize size(static_cast<int>(px(THUMBNAIL_WIDTH) * ratio), static_cast<int>(px(THUMBNAIL_HEIGHT) * ratio));

	QPixmap pixmap = QPixmap::fromImage(image.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).copy(0, 0, size.width(), size.height()));
	pixmap.setDevicePixelRatio(ratio);
	box.setPixmap(pixmap);
}

void ui::StartScreenDialog::pictureReady(const QString& path, const QImage& image) {
	const QList<QPointer<QLabel>> boxes = this->pendingPictures_.values(path);
	this->pendingPictures_.remove(path);

	for (const QPointer<QLabel>& box : boxes) {
		// A picture that could not be read comes as the placeholder of the mod previews, which is not what this shows.
		if (box && image.cacheKey() != this->thumbnails_.placeholder().cacheKey())
			this->setPicture(*box, image);
	}
}

void ui::StartScreenDialog::refresh(const std::vector<editor::LayoutTemplate>& templates) {
	// The settings can change it too.
	const QSignalBlocker blocker(this->showOnStartup_);
	this->showOnStartup_->setChecked(this->config_.get().showStartScreen);

	this->recent_->clear();
	this->templates_->clear();
	this->pendingPictures_.clear();

	const std::vector<std::filesystem::path> entries = this->recentFiles_.getEntries();
	for (const std::filesystem::path& entry : entries) {
		const QString path = QString::fromStdWString(entry.generic_wstring());

		// The icon of the format the file is written in, as in Open Recent.
		QString icon = FALLBACK_ICON;
		if (const std::optional<editor::LayoutFormat> format = editor::LayoutFiles::getFormat(entry)) {
			const char* iconName = "relayout";
			if (*format == editor::LayoutFormat::JsonGui)
				iconName = "jsongui";
			else if (*format == editor::LayoutFormat::GuiInterface)
				iconName = "guiinterface";

			icon = QString("$RGE_DATA/Icons/large/format-%1.svg").arg(iconName);
		}

		this->addRow(*this->recent_, icon, QString::fromStdWString(entry.filename().generic_wstring()), QString::fromStdWString(entry.parent_path().generic_wstring()), path, path, Qt::ElideMiddle, editor::LayoutPreviews::getCachePath(entry));
	}

	for (const editor::LayoutTemplate& layoutTemplate : templates) {
		const QString path = QString::fromStdWString(layoutTemplate.path.generic_wstring());
		const QString source = QString::fromStdString(layoutTemplate.source);
		const QString description = QString::fromStdString(layoutTemplate.description);

		// An addon's template says whose it is.
		const QString detail = layoutTemplate.source == "Built-in" ? description : (description.isEmpty() ? source : QString("%1 - %2").arg(source, description));
		this->addRow(*this->templates_, TEMPLATE_ICON, QString::fromStdString(layoutTemplate.name), detail, path, QString("%1\n%2").arg(source, description), Qt::ElideRight, editor::LayoutPreviews::getSidecarPath(layoutTemplate.path));
	}

	if (this->recent_->count() > 0)
		this->recent_->setCurrentRow(0);

	if (this->templates_->count() > 0)
		this->templates_->setCurrentRow(0);

	this->emptyRecent_->setVisible(this->recent_->count() == 0);
	this->recent_->setVisible(this->recent_->count() > 0);
	this->emptyTemplates_->setVisible(this->templates_->count() == 0);
	this->templates_->setVisible(this->templates_->count() > 0);

	markPicked(*this->recent_);
	markPicked(*this->templates_);

	this->showPage(RECENT_PAGE);
}
