#include "StartScreenDialog.hpp"

#include <Editor/Files/LayoutFiles.hpp>
#include <Editor/Files/RecentFiles.hpp>

#include <Platform/Config/Config.hpp>

#include <Scripting/Api/ApiRegistry.hpp>

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Workbench/Splash.hpp>

#include <QtCore/QEvent>
#include <QtCore/QFileInfo>
#include <QtCore/QSignalBlocker>
#include <QtGui/QColor>
#include <QtGui/QFontMetrics>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

ui::StartScreenDialog::StartScreenDialog(QWidget* parent, IconCache& icons, platform::FileSystem& fileSystem, platform::Config& config, const editor::RecentFiles& recentFiles) :
	ui::FramelessDialog(parent, icons),
	icons_(icons),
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
	QPushButton* openLayout = new QPushButton("Open Layout...", side);
	QPushButton* settings = new QPushButton("Settings...", side);
	for (QPushButton* button : { newLayout, openLayout, settings })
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
	sideLayout->addWidget(openLayout);
	sideLayout->addWidget(settings);
	sideLayout->addStretch(1);
	sideLayout->addWidget(links);
	sideLayout->addWidget(showOnStartup);

	// The right column: the recent layouts.
	QWidget* main = new QWidget(this->body());

	QLabel* heading = new QLabel("Recent Layouts", main);
	heading->setObjectName("StartHeading");

	this->recent_ = new QListWidget(main);
	this->recent_->setObjectName("StartRecent");
	this->recent_->setFocusPolicy(Qt::StrongFocus);
	this->recent_->setSelectionMode(QAbstractItemView::SingleSelection);
	this->recent_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);

	this->empty_ = new QLabel("No recent layouts yet.\nCreate a new one, or open an existing .regui file.", main);
	this->empty_->setObjectName("StartEmpty");
	this->empty_->setAlignment(Qt::AlignCenter);

	QVBoxLayout* mainLayout = new QVBoxLayout(main);
	mainLayout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_4);
	mainLayout->setSpacing(SPACE_2);
	mainLayout->addWidget(heading);
	mainLayout->addWidget(this->recent_, 1);
	mainLayout->addWidget(this->empty_, 1);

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
	QObject::connect(this->recent_, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) -> void {
		const QString path = item->data(PATH_ROLE).toString();
		this->accept();
		Q_EMIT this->onRecentRequested(path);
	});
	QObject::connect(showOnStartup, &QCheckBox::toggled, this, [this](bool checked) -> void {
		this->config_.edit().showStartScreen = checked;
		(void)this->config_.save();
	});

	if (parent)
		parent->installEventFilter(this);

	this->refresh();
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

void ui::StartScreenDialog::refresh() {
	// The settings can change it too.
	const QSignalBlocker blocker(this->showOnStartup_);
	this->showOnStartup_->setChecked(this->config_.get().showStartScreen);

	this->recent_->clear();

	const std::vector<std::filesystem::path> entries = this->recentFiles_.getEntries();

	const QFontMetrics metrics(this->recent_->font());
	const int textWidth = px(DIALOG_WIDTH - SIDE_WIDTH - SPACE_4 * 4);

	for (const std::filesystem::path& entry : entries) {
		const QString path = QString::fromStdWString(entry.generic_wstring());

		QLabel* name = new QLabel(QString::fromStdString(entry.filename().generic_string()).replace('&', "&&"));
		name->setObjectName("StartRecentName");

		QLabel* folder = new QLabel(metrics.elidedText(QString::fromStdString(entry.parent_path().generic_string()), Qt::ElideMiddle, textWidth).replace('&', "&&"));
		folder->setObjectName("StartRecentPath");

		// The row is the list's: a click on the labels is a click on the row.
		QWidget* row = new QWidget();
		row->setAttribute(Qt::WA_TransparentForMouseEvents);
		QHBoxLayout* rowLayout = new QHBoxLayout(row);
		rowLayout->setContentsMargins(SPACE_3, SPACE_1, SPACE_3, SPACE_1);
		rowLayout->setSpacing(SPACE_3);

		// The icon of the format the file is written in, as in Open Recent. A file of no known format keeps the space, so the names line up.
		QLabel* icon = new QLabel(row);
		fixSize(icon, ICON_SIZE, ICON_SIZE);
		if (const std::optional<editor::LayoutFormat> format = editor::LayoutFiles::getFormat(entry)) {
			const char* iconName = "relayout";
			if (*format == editor::LayoutFormat::JsonGui)
				iconName = "jsongui";
			else if (*format == editor::LayoutFormat::GuiInterface)
				iconName = "guiinterface";

			icon->setPixmap(this->icons_.icon(std::string("$RGE_DATA/Icons/format-") + iconName + ".svg", ICON_SIZE, QColor(ICON_COLOUR)).pixmap(px(ICON_SIZE)));
		}
		rowLayout->addWidget(icon);

		QVBoxLayout* texts = new QVBoxLayout();
		texts->setContentsMargins(0, 0, 0, 0);
		texts->setSpacing(0);
		texts->addWidget(name);
		texts->addWidget(folder);
		rowLayout->addLayout(texts, 1);

		QListWidgetItem* item = new QListWidgetItem(this->recent_);
		item->setData(PATH_ROLE, path);
		item->setToolTip(path);
		item->setSizeHint(QSize(0, px(ROW_HEIGHT)));
		this->recent_->setItemWidget(item, row);
	}

	const bool hasRecent = this->recent_->count() > 0;
	if (hasRecent)
		this->recent_->setCurrentRow(0);

	// Enter opens the newest layout, or starts a new one when there is none.
	this->newLayout_->setDefault(!hasRecent);
	(hasRecent ? static_cast<QWidget*>(this->recent_) : static_cast<QWidget*>(this->newLayout_))->setFocus();

	this->recent_->setVisible(!entries.empty());
	this->empty_->setVisible(entries.empty());
}
