#include "SettingsDialog.hpp"

#include <Base/Automation/Automation.hpp>

#include <Editor/Commands/Command.hpp>
#include <Editor/Commands/CommandRegistry.hpp>
#include <Editor/Content/ContentBrowser.hpp>

#include <Platform/Config/Config.hpp>

#include <Scripting/LuaRuntime.hpp>

#include <UI/FilePicker/FilePickerDialog.hpp>
#include <UI/Widgets/ColorPickerDialog.hpp>
#include <UI/Widgets/ConfirmDialog.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Widgets/Scale.hpp>

#include <QtCore/QFileInfo>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QKeySequence>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QKeySequenceEdit>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStyle>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>


constexpr int DIALOG_WIDTH = 880;
constexpr int DIALOG_HEIGHT = 620;
constexpr int NAV_WIDTH = 176;
constexpr int PAGE_COUNT = 7;
constexpr int NAV_ROW_HEIGHT = 32;

constexpr int MIN_FONT_SIZE = 10;
constexpr int MAX_FONT_SIZE = 20;
constexpr int MIN_CONSOLE_FONT_SIZE = 8;
constexpr int MAX_CONSOLE_FONT_SIZE = 28;
constexpr int MIN_CONSOLE_ENTRIES = 100;
constexpr int MAX_CONSOLE_ENTRIES = 50000;
constexpr int CONSOLE_ENTRIES_STEP = 500;
constexpr int FONT_APPLY_DELAY_MILLISECONDS = 400;

constexpr int COMMAND_ROLE = Qt::UserRole;

// What a command's id prefix is called in the keybinding list.
[[nodiscard]] static QString groupTitle(const std::string& commandId) {
	const std::string prefix = commandId.substr(0, commandId.find('.'));

	if (prefix == "file") return "File";
	if (prefix == "edit") return "Edit";
	if (prefix == "view") return "View";
	if (prefix == "panel") return "Panels";
	if (prefix == "help") return "Help";

	return QString::fromStdString(prefix);
}

[[nodiscard]] static int groupRank(const std::string& commandId) {
	const std::string prefix = commandId.substr(0, commandId.find('.'));

	int rank = 0;
	for (const char* known : { "file", "edit", "view", "panel", "help" }) {
		if (prefix == known)
			return rank;

		++rank;
	}

	return rank;
}

[[nodiscard]] static QString shortcutText(const std::vector<std::string>& shortcuts) {
	QStringList texts;
	for (const std::string& shortcut : shortcuts)
		texts.push_back(QKeySequence::fromString(QString::fromStdString(shortcut), QKeySequence::PortableText).toString(QKeySequence::NativeText));

	return texts.join(", ");
}

// One setting: a title and a description on the left, its control on the right.
static QWidget* addRow(QVBoxLayout* page, const QString& title, const QString& description, QWidget* control) {
	QWidget* row = new QWidget();
	row->setObjectName("SettingRow");

	QHBoxLayout* layout = new QHBoxLayout(row);
	layout->setContentsMargins(0, ui::SPACE_2, 0, ui::SPACE_2);
	layout->setSpacing(ui::SPACE_4);

	QVBoxLayout* texts = new QVBoxLayout();
	texts->setSpacing(0);

	QLabel* titleLabel = new QLabel(title, row);
	titleLabel->setObjectName("SettingTitle");
	texts->addWidget(titleLabel);

	if (!description.isEmpty()) {
		QLabel* descriptionLabel = new QLabel(description, row);
		descriptionLabel->setObjectName("SettingDescription");
		descriptionLabel->setWordWrap(true);
		texts->addWidget(descriptionLabel);
	}

	layout->addLayout(texts, 1);
	layout->addWidget(control, 0, Qt::AlignRight | Qt::AlignVCenter);
	page->addWidget(row);
	return row;
}

static void addHeading(QVBoxLayout* page, const QString& text) {
	QLabel* heading = new QLabel(text);
	heading->setObjectName("SettingHeading");
	page->addWidget(heading);
}

[[nodiscard]] static QWidget* beginPage(QVBoxLayout*& layout, const QString& title) {
	QWidget* page = new QWidget();
	layout = new QVBoxLayout(page);
	layout->setContentsMargins(ui::SPACE_4 + ui::SPACE_2, ui::SPACE_3, ui::SPACE_4 + ui::SPACE_2, ui::SPACE_3);
	layout->setSpacing(0);

	addHeading(layout, title);
	return page;
}

ui::SettingsDialog::SettingsDialog(QWidget* parent, ui::IconCache& icons, ui::ThumbnailLoader& thumbnails, ui::FileIcons& fileIcons, editor::ContentBrowser& browser, platform::Config& config, editor::CommandRegistry& commands, scripting::LuaRuntime& lua) :
	ui::FramelessDialog(parent, icons, false),
	config_(config),
	commands_(commands),
	lua_(lua),
	browser_(browser),
	icons_(icons),
	thumbnails_(thumbnails),
	fileIcons_(fileIcons) {

	this->setObjectName("SettingsDialog");
	this->body()->setObjectName("SettingsBody");
	this->setWindowTitle("Settings");
	this->setMinimumSize(DIALOG_WIDTH * 3 / 4, DIALOG_HEIGHT * 3 / 4);
	this->resize(DIALOG_WIDTH, DIALOG_HEIGHT);

	QListWidget* nav = new QListWidget(this->body());
	nav->setObjectName("SettingsNav");
	nav->setFocusPolicy(Qt::NoFocus);
	nav->addItems({ "General", "Appearance", "Background", "Viewport", "Console", "Addons", "Keybindings" });

	this->pages_ = new QStackedWidget(this->body());
	this->pages_->setObjectName("SettingsPages");
	for (int page = 0; page < PAGE_COUNT; ++page)
		this->pages_->addWidget(this->buildPage(static_cast<SettingsPage>(page)));

	// The navigation, and below it the button that resets everything.
	QWidget* navColumn = new QWidget(this->body());
	navColumn->setObjectName("SettingsNavColumn");
	fixWidth(navColumn, NAV_WIDTH);

	QPushButton* resetEverything = new QPushButton("Reset all settings", navColumn);
	resetEverything->setObjectName("ResetAllButton");

	QVBoxLayout* navLayout = new QVBoxLayout(navColumn);
	navLayout->setContentsMargins(0, 0, 0, 0);
	navLayout->setSpacing(0);
	navLayout->addWidget(nav, 1);

	QVBoxLayout* resetLayout = new QVBoxLayout();
	resetLayout->setContentsMargins(ui::SPACE_3, ui::SPACE_2, ui::SPACE_3, ui::SPACE_3);
	resetLayout->addWidget(resetEverything);
	navLayout->addLayout(resetLayout);

	QHBoxLayout* layout = new QHBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(navColumn);
	layout->addWidget(this->pages_, 1);

	QObject::connect(resetEverything, &QPushButton::clicked, this, [this]() -> void { this->resetAll(); });

	QObject::connect(nav, &QListWidget::currentRowChanged, this->pages_, &QStackedWidget::setCurrentIndex);
	nav->setCurrentRow(0);
}

void ui::SettingsDialog::showPage(SettingsPage page) {
	// The viewport may have changed the canvas size since the page was built.
	this->rebuildPages();

	QListWidget* nav = this->findChild<QListWidget*>("SettingsNav");

	// Row heights are set here so they follow the interface scale.
	for (int row = 0; row < nav->count(); ++row)
		nav->item(row)->setSizeHint(QSize(0, px(NAV_ROW_HEIGHT)));

	nav->setCurrentRow(static_cast<int>(page));

	this->show();

	// A program that works the editor must not take the focus from the user.
	if (!base::Automation::isActive()) {
		this->raise();
		this->activateWindow();
	}
}

void ui::SettingsDialog::save() {
	(void)this->config_.save();
	Q_EMIT this->onChanged();
}

QWidget* ui::SettingsDialog::buildGeneralPage() {
	QVBoxLayout* layout = nullptr;
	QWidget* page = beginPage(layout, "General");

	this->addToggle(layout, page, "Start screen", "Show the start screen with the recent layouts when the editor starts. It is always under Help > Start Screen.", &platform::Configuration::showStartScreen);

	this->addToggle(layout, page, "Hot reload notifications", "Show a notification when a style sheet, script, mod preview or the mod list reloads.", &platform::Configuration::showHotReloadToasts);

	this->addToggle(layout, page, "MCP server", "Lets other programs, such as an AI assistant, control this editor over the Model Context Protocol. It only accepts connections from this computer.", &platform::Configuration::mcpEnabled);
	QSpinBox* port = new QSpinBox(page);
	port->setRange(1024, 65535);
	port->setValue(this->config_.get().mcpPort);
	fixWidth(port, ui::SPACE_4 * 10);
	addRow(layout, "MCP server port", "The server listens on http://127.0.0.1:<port>/mcp.", port);

	// Typing a port passes through many values; the server moves only once the user stops.
	QTimer* applyPort = new QTimer(this);
	applyPort->setSingleShot(true);
	applyPort->setInterval(FONT_APPLY_DELAY_MILLISECONDS);
	QObject::connect(applyPort, &QTimer::timeout, this, [this]() -> void { this->save(); });
	QObject::connect(port, &QSpinBox::valueChanged, this, [this, applyPort](int value) -> void {
		this->config_.edit().mcpPort = value;
		applyPort->start();
	});

	this->addToggle(layout, page, "Sound", "Plays the game's GUI sounds, such as button clicks, while Test Mode is open.", &platform::Configuration::soundEnabled);
	QSpinBox* volume = new QSpinBox(page);
	volume->setRange(0, 100);
	volume->setSuffix(" %");
	volume->setValue(this->config_.get().soundVolume);
	fixWidth(volume, ui::SPACE_4 * 8);
	addRow(layout, "Sound volume", "How loud the GUI sounds are.", volume);
	QObject::connect(volume, &QSpinBox::valueChanged, this, [this](int value) -> void {
		this->config_.edit().soundVolume = value;
		this->save();
	});

	return this->finishPage(layout, page, SettingsPage::General);
}

QWidget* ui::SettingsDialog::buildAppearancePage() {
	QVBoxLayout* layout = nullptr;
	QWidget* page = beginPage(layout, "Appearance");

	QSpinBox* fontSize = new QSpinBox(page);
	fontSize->setRange(MIN_FONT_SIZE, MAX_FONT_SIZE);
	fontSize->setSuffix(" px");
	fontSize->setValue(this->config_.get().fontSize);
	fixWidth(fontSize, ui::SPACE_4 * 8);
	addRow(layout, "Interface font size", "The size of the text in menus, panels and dialogs.", fontSize);

	// Applying a font size restyles every widget, so stepping through values waits until the user stops.
	QTimer* apply = new QTimer(this);
	apply->setSingleShot(true);
	apply->setInterval(FONT_APPLY_DELAY_MILLISECONDS);
	QObject::connect(apply, &QTimer::timeout, this, [this]() -> void { this->save(); });

	QObject::connect(fontSize, &QSpinBox::valueChanged, this, [this, apply](int value) -> void {
		this->config_.edit().fontSize = value;
		apply->start();
	});

	return this->finishPage(layout, page, SettingsPage::Appearance);
}

QString ui::SettingsDialog::pickFile(const QString& title, const QString& current, const std::vector<std::string>& extensions) {
	editor::FilePickerRequest request;
	request.title = title.toStdString();
	request.confirmText = "Choose";
	request.allowComputer = true;
	request.extensions = extensions;

	// It starts where the last file was, on the disk: these files are rarely in a mod.
	request.defaultContentPath = editor::COMPUTER_ROOT;
	const QFileInfo last(current);
	if (last.isFile())
		request.defaultPath = std::filesystem::path(last.absolutePath().toStdWString());

	const std::optional<editor::FilePickerResult> result = FilePickerDialog::pick(this, this->browser_, request, this->icons_, this->thumbnails_, this->fileIcons_);
	if (!result || !result->isValid() || !result->isComputer())
		return QString();

	return QString::fromStdString(result->getFullPath());
}

QWidget* ui::SettingsDialog::buildBackgroundPage() {
	QVBoxLayout* layout = nullptr;
	QWidget* page = beginPage(layout, "Background");

	const platform::Configuration& config = this->config_.get();

	QComboBox* mode = new QComboBox(page);
	mode->addItem("Scrap Mechanic picture", "game");
	mode->addItem("Picture file", "image");
	mode->addItem("Video file", "video");
	mode->addItem("Solid color", "color");
	mode->setCurrentIndex(std::max(0, mode->findData(QString::fromStdString(config.backgroundMode))));
	fixWidth(mode, ui::SPACE_4 * 14);
	addRow(layout, "Background", "What is drawn behind the canvas. A video only plays while Live Preview is on.", mode);

	// A file field with a button that opens the editor's file picker.
	const auto makePathControl = [this, page](const QString& pickerTitle, const std::vector<std::string>& extensions, std::string platform::Configuration::* member) -> QWidget* {
		QWidget* control = new QWidget(page);
		QHBoxLayout* controlLayout = new QHBoxLayout(control);
		controlLayout->setContentsMargins(0, 0, 0, 0);
		controlLayout->setSpacing(ui::SPACE_2);

		QLineEdit* edit = new QLineEdit(QString::fromStdString(this->config_.get().*member), control);
		edit->setPlaceholderText("No file chosen");
		fixWidth(edit, ui::SPACE_4 * 14);
		controlLayout->addWidget(edit);

		QPushButton* browse = new QPushButton("Browse...", control);
		controlLayout->addWidget(browse);

		const auto commit = [this, member, edit]() -> void {
			const std::string path = edit->text().trimmed().toStdString();
			if (this->config_.get().*member == path)
				return;

			this->config_.edit().*member = path;
			this->save();
		};

		QObject::connect(edit, &QLineEdit::editingFinished, this, commit);
		QObject::connect(browse, &QPushButton::clicked, this, [this, pickerTitle, extensions, edit, commit]() -> void {
			const QString path = this->pickFile(pickerTitle, edit->text(), extensions);
			if (path.isEmpty())
				return;

			edit->setText(path);
			commit();
		});

		return control;
	};

	QWidget* imageRow = addRow(layout, "Picture", "A PNG, JPG, BMP, TGA, GIF or WebP file.", makePathControl("Choose a background picture", { ".png", ".jpg", ".jpeg", ".bmp", ".tga", ".gif", ".webp" }, &platform::Configuration::backgroundImage));
	QWidget* videoRow = addRow(layout, "Video", "An mp4, mov, mkv, webm or avi file. It repeats and has no sound.", makePathControl("Choose a background video", { ".mp4", ".mov", ".mkv", ".webm", ".avi" }, &platform::Configuration::backgroundVideo));

	QComboBox* fit = new QComboBox(page);
	fit->addItem("Show all (bars)", "contain");
	fit->addItem("Fill (crop the edges)", "cover");
	fit->addItem("Stretch", "stretch");
	fit->setCurrentIndex(std::max(0, fit->findData(QString::fromStdString(config.backgroundFit))));
	fixWidth(fit, ui::SPACE_4 * 14);
	QWidget* fitRow = addRow(layout, "Fit", "How the picture fills the canvas when their shapes differ.", fit);
	QObject::connect(fit, &QComboBox::currentIndexChanged, this, [this, fit]() -> void {
		this->config_.edit().backgroundFit = fit->currentData().toString().toStdString();
		this->save();
	});

	QSpinBox* dim = new QSpinBox(page);
	dim->setRange(0, 100);
	dim->setSuffix(" %");
	dim->setValue(config.backgroundDim);
	fixWidth(dim, ui::SPACE_4 * 8);
	addRow(layout, "Darken", "Dims the picture so the widgets stand out. 100 % is black.", dim);
	QObject::connect(dim, &QSpinBox::valueChanged, this, [this](int value) -> void {
		this->config_.edit().backgroundDim = value;
		this->save();
	});

	QPushButton* color = new QPushButton(page);
	fixWidth(color, ui::SPACE_4 * 8);
	const auto showColor = [color](const QColor& value) -> void {
		color->setText(value.name().toUpper());
		color->setStyleSheet(QString("QPushButton { background-color: %1; color: %2; }").arg(value.name(), value.lightness() > 128 ? "#000000" : "#ffffff"));
	};
	showColor(QColor(QString::fromStdString(config.backgroundColor)).isValid() ? QColor(QString::fromStdString(config.backgroundColor)) : QColor(Qt::black));
	addRow(layout, "Color", "The bars around the picture, or the whole background for a solid color.", color);
	QObject::connect(color, &QPushButton::clicked, this, [this, showColor]() -> void {
		const QColor current(QString::fromStdString(this->config_.get().backgroundColor));
		const std::optional<QColor> chosen = ColorPickerDialog::pick(this, this->icons_, current.isValid() ? current : QColor(Qt::black), "Background color");
		if (!chosen)
			return;

		showColor(*chosen);
		this->config_.edit().backgroundColor = chosen->name().toStdString();
		this->save();
	});

	QWidget* pauseRow = this->addToggle(layout, page, "Pause when in the background", "A video stands still while another window is in front of the editor, which saves the CPU.", &platform::Configuration::backgroundPauseUnfocused);

	QComboBox* videoHeight = new QComboBox(page);
	for (const int height : { 480, 720, 1080, 1440, 2160 })
		videoHeight->addItem(QString("%1p").arg(height), height);

	videoHeight->setCurrentIndex(std::max(0, videoHeight->findData(config.backgroundVideoMaxHeight)));
	fixWidth(videoHeight, ui::SPACE_4 * 8);
	QWidget* videoHeightRow = addRow(layout, "Video quality", "A taller video is scaled down to this height. Lower is lighter on the CPU.", videoHeight);
	QObject::connect(videoHeight, &QComboBox::currentIndexChanged, this, [this, videoHeight]() -> void {
		this->config_.edit().backgroundVideoMaxHeight = videoHeight->currentData().toInt();
		this->save();
	});

	// Only the rows of the chosen kind of background are shown.
	const auto showRows = [imageRow, videoRow, fitRow, pauseRow, videoHeightRow](const QString& value) -> void {
		imageRow->setVisible(value == "image");
		videoRow->setVisible(value == "video");
		pauseRow->setVisible(value == "video");
		videoHeightRow->setVisible(value == "video");
		fitRow->setVisible(value != "color");
	};
	showRows(mode->currentData().toString());

	QObject::connect(mode, &QComboBox::currentIndexChanged, this, [this, mode, showRows]() -> void {
		const QString value = mode->currentData().toString();
		showRows(value);

		this->config_.edit().backgroundMode = value.toStdString();
		this->save();
	});

	return this->finishPage(layout, page, SettingsPage::Background);
}

QWidget* ui::SettingsDialog::buildViewportPage() {
	QVBoxLayout* layout = nullptr;
	QWidget* page = beginPage(layout, "Viewport");

	const platform::Configuration& config = this->config_.get();
	this->addToggle(layout, page, "Show grid", "Draw the background checkerboard when the editor starts.", &platform::Configuration::showGrid);
	this->addToggle(layout, page, "Snap to grid", "Snap dragged widgets to the snap grid when the editor starts. Hold Shift while dragging to skip it.", &platform::Configuration::snapToGrid);
	this->addToggle(layout, page, "Auto MyGUI resolution", "Pick the MyGUI resolution (skins and fonts) that fits the canvas size when the editor starts.", &platform::Configuration::matchResolution);

	this->addToggle(layout, page, "Show snap grid", "Draw the snap grid over the canvas while Snap to grid is on.", &platform::Configuration::showSnapGrid);
	QSpinBox* snapSize = new QSpinBox(page);
	snapSize->setRange(1, 256);
	snapSize->setSuffix(" px");
	snapSize->setValue(config.snapGridSize);
	fixWidth(snapSize, ui::SPACE_4 * 8);
	addRow(layout, "Snap grid size", "The spacing widgets snap to, in layout units, measured from the top left of their parent. It also sets the steps of the arrow keys.", snapSize);
	QObject::connect(snapSize, &QSpinBox::valueChanged, this, [this](int value) -> void {
		this->config_.edit().snapGridSize = value;
		this->save();
	});

	QWidget* size = new QWidget(page);
	QHBoxLayout* sizeLayout = new QHBoxLayout(size);
	sizeLayout->setContentsMargins(0, 0, 0, 0);
	sizeLayout->setSpacing(ui::SPACE_2);

	QSpinBox* width = new QSpinBox(size);
	QSpinBox* height = new QSpinBox(size);
	for (QSpinBox* box : { width, height }) {
		box->setRange(320, 7680);
		fixWidth(box, ui::SPACE_4 * 6);
		sizeLayout->addWidget(box);
	}

	width->setValue(config.canvasWidth);
	height->setValue(config.canvasHeight);
	sizeLayout->insertWidget(1, new QLabel("x", size));

	addRow(layout, "Canvas size", "The canvas size the editor starts with, in pixels. It follows the size you last picked in the viewport.", size);

	QObject::connect(width, &QSpinBox::valueChanged, this, [this](int value) -> void {
		this->config_.edit().canvasWidth = value;
		this->save();
	});
	QObject::connect(height, &QSpinBox::valueChanged, this, [this](int value) -> void {
		this->config_.edit().canvasHeight = value;
		this->save();
	});

	return this->finishPage(layout, page, SettingsPage::Viewport);
}

QWidget* ui::SettingsDialog::buildConsolePage() {
	QVBoxLayout* layout = nullptr;
	QWidget* page = beginPage(layout, "Console");

	const platform::Configuration& config = this->config_.get();

	QSpinBox* fontSize = new QSpinBox(page);
	fontSize->setRange(MIN_CONSOLE_FONT_SIZE, MAX_CONSOLE_FONT_SIZE);
	fontSize->setSuffix(" px");
	fontSize->setValue(config.consoleFontSize);
	fixWidth(fontSize, ui::SPACE_4 * 8);
	addRow(layout, "Font size", "The size of the text in the Output panel and its Lua prompt.", fontSize);

	QObject::connect(fontSize, &QSpinBox::valueChanged, this, [this](int value) -> void {
		this->config_.edit().consoleFontSize = value;
		this->save();
	});

	QSpinBox* entries = new QSpinBox(page);
	entries->setRange(MIN_CONSOLE_ENTRIES, MAX_CONSOLE_ENTRIES);
	entries->setSingleStep(CONSOLE_ENTRIES_STEP);
	entries->setValue(config.consoleMaxEntries);
	fixWidth(entries, ui::SPACE_4 * 8);
	addRow(layout, "History length", "How many log lines the Output panel keeps. Older ones are dropped.", entries);

	QObject::connect(entries, &QSpinBox::valueChanged, this, [this](int value) -> void {
		this->config_.edit().consoleMaxEntries = value;
		this->save();
	});

	this->addToggle(layout, page, "Word wrap", "Wrap long lines instead of scrolling sideways.", &platform::Configuration::consoleWordWrap);
	this->addToggle(layout, page, "Show timestamps", "Start each line with the time and process id.", &platform::Configuration::consoleShowTimestamps);
	this->addToggle(layout, page, "Follow new output", "Keep the view at the newest line while it is scrolled to the end.", &platform::Configuration::consoleAutoScroll);

	return this->finishPage(layout, page, SettingsPage::Console);
}

QWidget* ui::SettingsDialog::addToggle(QVBoxLayout* layout, QWidget* page, const QString& title, const QString& description, bool platform::Configuration::* member) {
	QCheckBox* box = new QCheckBox(page);
	box->setChecked(this->config_.get().*member);
	QWidget* row = addRow(layout, title, description, box);

	QObject::connect(box, &QCheckBox::toggled, this, [this, member](bool checked) -> void {
		this->config_.edit().*member = checked;
		this->save();
	});

	return row;
}

QWidget* ui::SettingsDialog::finishPage(QVBoxLayout* layout, QWidget* page, SettingsPage which, bool addStretch) {
	if (addStretch)
		layout->addStretch(1);

	QPushButton* reset = new QPushButton("Reset page", page);
	reset->setToolTip("Put every setting on this page back to its default");

	QHBoxLayout* footer = new QHBoxLayout();
	footer->setContentsMargins(0, ui::SPACE_3, 0, 0);
	footer->addStretch(1);
	footer->addWidget(reset);
	layout->addLayout(footer);

	QObject::connect(reset, &QPushButton::clicked, this, [this, which]() -> void { this->resetPage(which); });
	return page;
}

QWidget* ui::SettingsDialog::buildPage(SettingsPage page) {
	switch (page) {
	case SettingsPage::General: return this->buildGeneralPage();
	case SettingsPage::Appearance: return this->buildAppearancePage();
	case SettingsPage::Background: return this->buildBackgroundPage();
	case SettingsPage::Viewport: return this->buildViewportPage();
	case SettingsPage::Console: return this->buildConsolePage();
	case SettingsPage::Addons: return this->buildAddonsPage();
	case SettingsPage::Keybindings: return this->buildKeybindingsPage();
	}

	return nullptr;
}

void ui::SettingsDialog::rebuildPages() {
	const int current = this->pages_->currentIndex();

	for (int index = 0; index < PAGE_COUNT; ++index) {
		QWidget* old = this->pages_->widget(index);
		if (old) {
			this->pages_->removeWidget(old);
			old->deleteLater();
		}

		this->pages_->insertWidget(index, this->buildPage(static_cast<SettingsPage>(index)));
	}

	this->pages_->setCurrentIndex(current < 0 ? 0 : current);
}

void ui::SettingsDialog::resetPage(SettingsPage page) {
	const platform::Configuration defaults;
	platform::Configuration& config = this->config_.edit();

	switch (page) {
	case SettingsPage::General:
		config.showStartScreen = defaults.showStartScreen;
		config.showHotReloadToasts = defaults.showHotReloadToasts;
		config.mcpEnabled = defaults.mcpEnabled;
		config.mcpPort = defaults.mcpPort;
		config.soundEnabled = defaults.soundEnabled;
		config.soundVolume = defaults.soundVolume;
		break;
	case SettingsPage::Appearance:
		config.fontSize = defaults.fontSize;
		break;
	case SettingsPage::Background:
		config.backgroundMode = defaults.backgroundMode;
		config.backgroundImage = defaults.backgroundImage;
		config.backgroundVideo = defaults.backgroundVideo;
		config.backgroundFit = defaults.backgroundFit;
		config.backgroundDim = defaults.backgroundDim;
		config.backgroundColor = defaults.backgroundColor;
		config.backgroundPauseUnfocused = defaults.backgroundPauseUnfocused;
		config.backgroundVideoMaxHeight = defaults.backgroundVideoMaxHeight;
		break;
	case SettingsPage::Viewport:
		config.showGrid = defaults.showGrid;
		config.snapToGrid = defaults.snapToGrid;
		config.showSnapGrid = defaults.showSnapGrid;
		config.snapGridSize = defaults.snapGridSize;
		config.matchResolution = defaults.matchResolution;
		config.canvasWidth = defaults.canvasWidth;
		config.canvasHeight = defaults.canvasHeight;
		break;
	case SettingsPage::Console:
		config.consoleFontSize = defaults.consoleFontSize;
		config.consoleMaxEntries = defaults.consoleMaxEntries;
		config.consoleWordWrap = defaults.consoleWordWrap;
		config.consoleShowTimestamps = defaults.consoleShowTimestamps;
		config.consoleAutoScroll = defaults.consoleAutoScroll;
		break;
	case SettingsPage::Addons:
		for (const scripting::LuaRuntime::AddonInfo& addon : this->lua_.getAddons()) {
			std::string error;
			if (!addon.enabled && !this->lua_.setAddonEnabled(addon.id, true, error))
				(void)ConfirmDialog::ask(this, this->icons_, "Addons", QString::fromStdString(addon.name + ": " + error), WARNING_ICON, { { "OK", true } });
		}
		break;
	case SettingsPage::Keybindings:
		config.keybindings.clear();
		this->commands_.loadOverrides({});
		break;
	}

	this->save();
	this->rebuildPages();
}

void ui::SettingsDialog::resetAll() {
	if (ConfirmDialog::ask(this, this->icons_, "Reset all settings", "Put every setting back to its default? The window layout is kept.", WARNING_ICON, { { "Reset", false }, { "Cancel", true } }) != 0)
		return;

	// Everything but the window as it was left.
	platform::Configuration defaults;
	platform::Configuration& config = this->config_.edit();
	defaults.windowGeometry = config.windowGeometry;
	defaults.windowState = config.windowState;
	// Which addons are on is not a setting to reset here: the addons themselves are loaded or not.
	defaults.disabledAddons = config.disabledAddons;
	config = std::move(defaults);

	this->commands_.loadOverrides({});
	this->save();
	this->rebuildPages();
}

QWidget* ui::SettingsDialog::buildAddonsPage() {
	QVBoxLayout* layout = nullptr;
	QWidget* page = beginPage(layout, "Addons");

	const std::vector<scripting::LuaRuntime::AddonInfo> addons = this->lua_.getAddons();
	if (addons.empty()) {
		QLabel* none = new QLabel("No addons found. An addon is a mod with a reguieditor.config.json.", page);
		none->setObjectName("SettingDescription");
		none->setWordWrap(true);
		layout->addWidget(none);
	}

	for (const scripting::LuaRuntime::AddonInfo& addon : addons) {
		QString status = addon.loaded ? "Running." : addon.enabled ? "Failed to load. " + QString::fromStdString(addon.error) : "Off.";
		status += " " + QString::fromStdString(addon.id.toString());

		QCheckBox* box = new QCheckBox(page);
		box->setChecked(addon.enabled);
		addRow(layout, QString::fromStdString(addon.name), status, box);

		QObject::connect(box, &QCheckBox::toggled, this, [this, id = addon.id](bool checked) -> void {
			std::string error;
			if (!this->lua_.setAddonEnabled(id, checked, error))
				(void)ConfirmDialog::ask(this, this->icons_, "Addons", QString::fromStdString(error), WARNING_ICON, { { "OK", true } });

			// The page shows what is true now, also when the change was refused.
			QTimer::singleShot(0, this, [this]() -> void { this->rebuildPages(); });
		});
	}

	return this->finishPage(layout, page, SettingsPage::Addons);
}

QWidget* ui::SettingsDialog::buildKeybindingsPage() {
	QVBoxLayout* layout = nullptr;
	QWidget* page = beginPage(layout, "Keybindings");

	QWidget* bar = new QWidget(page);
	QHBoxLayout* barLayout = new QHBoxLayout(bar);
	barLayout->setContentsMargins(0, 0, 0, ui::SPACE_2);
	barLayout->setSpacing(ui::SPACE_2);

	this->shortcutFilter_ = new QLineEdit(bar);
	this->shortcutFilter_->setPlaceholderText("Search commands or shortcuts");
	this->shortcutFilter_->setClearButtonEnabled(true);
	barLayout->addWidget(this->shortcutFilter_, 1);

	layout->addWidget(bar);

	this->shortcutTree_ = new QTreeWidget(page);
	this->shortcutTree_->setObjectName("ShortcutTree");
	this->shortcutTree_->setColumnCount(3);
	this->shortcutTree_->setHeaderLabels({ "Command", "Shortcut", "Default" });
	this->shortcutTree_->setRootIsDecorated(true);
	this->shortcutTree_->setIndentation(ui::SPACE_3);
	this->shortcutTree_->setUniformRowHeights(true);
	this->shortcutTree_->setSelectionMode(QAbstractItemView::SingleSelection);
	this->shortcutTree_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	this->shortcutTree_->header()->setStretchLastSection(false);
	this->shortcutTree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	this->shortcutTree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	this->shortcutTree_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	layout->addWidget(this->shortcutTree_, 1);

	QWidget* editor = new QWidget(page);
	editor->setObjectName("ShortcutEditor");
	QHBoxLayout* editorLayout = new QHBoxLayout(editor);
	editorLayout->setContentsMargins(0, ui::SPACE_2, 0, 0);
	editorLayout->setSpacing(ui::SPACE_2);

	this->shortcutEdit_ = new QKeySequenceEdit(editor);
	this->shortcutEdit_->setMaximumSequenceLength(1);
	this->shortcutEdit_->setEnabled(false);
	fixWidth(this->shortcutEdit_, ui::SPACE_4 * 14);
	editorLayout->addWidget(this->shortcutEdit_);

	QPushButton* clear = new QPushButton("Unbind", editor);
	QPushButton* reset = new QPushButton("Reset", editor);
	editorLayout->addWidget(clear);
	editorLayout->addWidget(reset);

	this->shortcutMessage_ = new QLabel("Select a command, then press the keys to bind.", editor);
	this->shortcutMessage_->setObjectName("SettingDescription");
	editorLayout->addWidget(this->shortcutMessage_, 1);
	layout->addWidget(editor);

	this->rebuildShortcutTree();

	QObject::connect(this->shortcutFilter_, &QLineEdit::textChanged, this, [this]() -> void { this->applyShortcutFilter(); });
	QObject::connect(this->shortcutTree_, &QTreeWidget::currentItemChanged, this, [this]() -> void { this->selectedShortcutChanged(); });
	QObject::connect(this->shortcutEdit_, &QKeySequenceEdit::editingFinished, this, [this]() -> void { this->applyEditedShortcut(); });

	QObject::connect(clear, &QPushButton::clicked, this, [this]() -> void {
		if (!this->selectedCommandId().empty())
			this->setSelectedShortcuts({});
	});

	QObject::connect(reset, &QPushButton::clicked, this, [this]() -> void {
		const std::string id = this->selectedCommandId();
		if (id.empty())
			return;

		this->setSelectedShortcuts(this->commands_.getDefaultShortcuts(id));
	});

	// The table fills the page, so the page has no stretch that would take part of it.
	return this->finishPage(layout, page, SettingsPage::Keybindings, false);
}

std::string ui::SettingsDialog::selectedCommandId() const {
	const QTreeWidgetItem* item = this->shortcutTree_->currentItem();
	return item ? item->data(0, COMMAND_ROLE).toString().toStdString() : std::string();
}

void ui::SettingsDialog::refreshShortcutRow(QTreeWidgetItem* item) const {
	const std::string id = item->data(0, COMMAND_ROLE).toString().toStdString();

	item->setText(1, shortcutText(this->commands_.getShortcuts(id)));
	item->setText(2, shortcutText(this->commands_.getDefaultShortcuts(id)));

	QFont font = item->font(0);
	font.setBold(this->commands_.isCustomized(id));
	item->setFont(0, font);
	item->setFont(1, font);
}

void ui::SettingsDialog::rebuildShortcutTree() {
	this->shortcutTree_->clear();

	// Groups appear in a fixed order; commands keep their registration order inside one.
	std::vector<const editor::Command*> sorted;
	for (const editor::Command& command : this->commands_.getAll())
		sorted.push_back(&command);

	std::ranges::stable_sort(sorted, [](const editor::Command* a, const editor::Command* b) -> bool {
		return groupRank(a->id) < groupRank(b->id);
	});

	std::vector<std::pair<QString, QTreeWidgetItem*>> groups;
	for (const editor::Command* commandPointer : sorted) {
		const editor::Command& command = *commandPointer;
		const QString title = groupTitle(command.id);

		QTreeWidgetItem* group = nullptr;
		for (const auto& [name, item] : groups) {
			if (name == title)
				group = item;
		}

		if (!group) {
			group = new QTreeWidgetItem(this->shortcutTree_, QStringList(title));
			group->setFlags(Qt::ItemIsEnabled);
			group->setExpanded(true);
			groups.emplace_back(title, group);
		}

		QTreeWidgetItem* item = new QTreeWidgetItem(group, QStringList(QString::fromStdString(command.text)));
		item->setData(0, COMMAND_ROLE, QString::fromStdString(command.id));
		this->refreshShortcutRow(item);
	}

	this->applyShortcutFilter();
}

void ui::SettingsDialog::applyShortcutFilter() {
	const QString filter = this->shortcutFilter_->text().trimmed();

	for (int g = 0; g < this->shortcutTree_->topLevelItemCount(); ++g) {
		QTreeWidgetItem* group = this->shortcutTree_->topLevelItem(g);

		bool anyVisible = false;
		for (int c = 0; c < group->childCount(); ++c) {
			QTreeWidgetItem* item = group->child(c);
			const bool visible = filter.isEmpty()
				|| item->text(0).contains(filter, Qt::CaseInsensitive)
				|| item->text(1).contains(filter, Qt::CaseInsensitive);

			item->setHidden(!visible);
			anyVisible = anyVisible || visible;
		}

		group->setHidden(!anyVisible);
	}
}

void ui::SettingsDialog::selectedShortcutChanged() {
	const std::string id = this->selectedCommandId();
	this->shortcutEdit_->setEnabled(!id.empty());
	this->shortcutEdit_->clear();

	if (id.empty()) {
		this->shortcutMessage_->setText("Select a command, then press the keys to bind.");
		return;
	}

	const std::vector<std::string> shortcuts = this->commands_.getShortcuts(id);
	if (!shortcuts.empty())
		this->shortcutEdit_->setKeySequence(QKeySequence::fromString(QString::fromStdString(shortcuts.front()), QKeySequence::PortableText));

	this->shortcutMessage_->setText("Click the box and press the keys to bind.");
	this->shortcutMessage_->setProperty("error", false);
	this->shortcutMessage_->style()->unpolish(this->shortcutMessage_);
	this->shortcutMessage_->style()->polish(this->shortcutMessage_);
}

void ui::SettingsDialog::setSelectedShortcuts(std::vector<std::string> shortcuts) {
	QTreeWidgetItem* item = this->shortcutTree_->currentItem();
	if (!item)
		return;

	this->commands_.setShortcuts(item->data(0, COMMAND_ROLE).toString().toStdString(), std::move(shortcuts));
	this->config_.edit().keybindings = this->commands_.getOverrides();
	this->save();

	this->refreshShortcutRow(item);
	this->selectedShortcutChanged();
}

void ui::SettingsDialog::applyEditedShortcut() {
	const std::string id = this->selectedCommandId();
	const QKeySequence sequence = this->shortcutEdit_->keySequence();
	if (id.empty() || sequence.isEmpty())
		return;

	const std::string portable = sequence.toString(QKeySequence::PortableText).toStdString();

	// A shortcut belongs to one command; say which one holds it instead of silently stealing it.
	for (const editor::Command& other : this->commands_.getAll()) {
		if (other.id == id)
			continue;

		for (const std::string& existing : this->commands_.getShortcuts(other.id)) {
			if (existing != portable)
				continue;

			this->shortcutMessage_->setText(QString("%1 is used by \"%2\".").arg(sequence.toString(QKeySequence::NativeText), QString::fromStdString(other.text)));
			this->shortcutMessage_->setProperty("error", true);
			this->shortcutMessage_->style()->unpolish(this->shortcutMessage_);
			this->shortcutMessage_->style()->polish(this->shortcutMessage_);

			// Back to what the command has now.
			const std::vector<std::string> current = this->commands_.getShortcuts(id);
			this->shortcutEdit_->setKeySequence(current.empty() ? QKeySequence() : QKeySequence::fromString(QString::fromStdString(current.front()), QKeySequence::PortableText));
			return;
		}
	}

	this->setSelectedShortcuts({ portable });
}
