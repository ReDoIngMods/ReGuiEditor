#include "ResourcePickerDialog.hpp"

#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QCoreApplication>
#include <QtCore/QEvent>
#include <QtGui/QKeyEvent>
#include <QtGui/QPainter>
#include <QtGui/QPixmap>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <utility>

ui::ResourcePickerDialog::ResourcePickerDialog(QWidget* parent, IconCache& icons, std::vector<Entry> entries, const QString& current, const Options& options)
	: FramelessDialog(parent, icons), entries_(std::move(entries)), options_(options), current_(current) {
	this->setWindowTitle(options.title);
	this->setModal(true);
	fixWidth(this, options.previewKind == PreviewKind::None ? DIALOG_WIDTH - SIDE_WIDTH : DIALOG_WIDTH);

	this->search_ = new QLineEdit(this);
	this->search_->setPlaceholderText("Search");
	this->search_->setClearButtonEnabled(true);

	this->list_ = new QTreeWidget(this);
	this->list_->setObjectName("ResourceList");
	this->list_->setRootIsDecorated(false);
	this->list_->setUniformRowHeights(true);
	this->list_->setAllColumnsShowFocus(true);
	this->list_->setFrameShape(QFrame::NoFrame);
	this->list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	this->list_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);

	QStringList headers = { "Name" };
	headers << options.headers << "From";
	this->list_->setHeaderLabels(headers);
	this->list_->header()->setStretchLastSection(true);
	this->list_->setColumnWidth(0, px(NAME_COLUMN_WIDTH));
	for (int column = 1; column <= options.headers.size(); ++column)
		this->list_->setColumnWidth(column, px(COLUMN_WIDTH));

	this->list_->setMinimumHeight(px(LIST_HEIGHT));

	QWidget* listSide = new QWidget(this);
	QVBoxLayout* listLayout = new QVBoxLayout(listSide);
	listLayout->setContentsMargins(0, 0, 0, 0);
	listLayout->setSpacing(SPACE_2);
	listLayout->addWidget(this->search_);

	if (!options.fitText.isEmpty()) {
		this->onlyFit_ = new QCheckBox(options.fitText, this);
		this->onlyFit_->setChecked(true);
		listLayout->addWidget(this->onlyFit_);
	}

	if (!options.internalText.isEmpty()) {
		this->withInternal_ = new QCheckBox(options.internalText, this);
		listLayout->addWidget(this->withInternal_);
	}

	listLayout->addWidget(this->list_, 1);

	QWidget* content = new QWidget(this);
	QHBoxLayout* contentLayout = new QHBoxLayout(content);
	contentLayout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_2);
	contentLayout->setSpacing(SPACE_4);
	contentLayout->addWidget(listSide, 1);

	if (options.previewKind != PreviewKind::None) {
		QWidget* side = new QWidget(this);
		fixWidth(side, SIDE_WIDTH);
		this->buildSide(side);
		contentLayout->addWidget(side);
	}

	QWidget* footer = new QWidget(this);
	footer->setObjectName(QStringLiteral("ConfirmFooter"));
	footer->setAttribute(Qt::WA_StyledBackground, true);

	QHBoxLayout* footerLayout = new QHBoxLayout(footer);
	footerLayout->setContentsMargins(SPACE_2, SPACE_2, SPACE_2, SPACE_2);
	footerLayout->setSpacing(SPACE_2);
	footerLayout->addStretch(1);

	QPushButton* choose = new QPushButton(QStringLiteral("Choose"), this);
	choose->setAutoDefault(false);
	fixSize(choose, BUTTON_WIDTH, CONTROL_HEIGHT);
	footerLayout->addWidget(choose);

	QPushButton* cancel = new QPushButton(QStringLiteral("Cancel"), this);
	cancel->setAutoDefault(false);
	fixSize(cancel, BUTTON_WIDTH, CONTROL_HEIGHT);
	footerLayout->addWidget(cancel);

	QVBoxLayout* layout = new QVBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(content, 1);
	layout->addWidget(footer);

	QObject::connect(this->search_, &QLineEdit::textChanged, this, [this]() -> void { this->fill(); });
	if (this->onlyFit_)
		QObject::connect(this->onlyFit_, &QCheckBox::toggled, this, [this]() -> void { this->fill(); });

	if (this->withInternal_)
		QObject::connect(this->withInternal_, &QCheckBox::toggled, this, [this]() -> void { this->fill(); });

	QObject::connect(this->list_, &QTreeWidget::currentItemChanged, this, [this]() -> void { this->showPicture(); });
	QObject::connect(this->list_, &QTreeWidget::itemDoubleClicked, this, [this]() -> void { this->choose(); });
	QObject::connect(choose, &QPushButton::clicked, this, [this]() -> void { this->choose(); });
	QObject::connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

	// Arrow keys move in the list while the typing goes to the search.
	this->search_->installEventFilter(this);

	this->fill();
	this->search_->setFocus();
}

void ui::ResourcePickerDialog::buildSide(QWidget* side) {
	QVBoxLayout* layout = new QVBoxLayout(side);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(SPACE_2);

	this->picture_ = new QLabel(side);
	this->picture_->setObjectName("ResourcePicture");
	this->picture_->setAlignment(Qt::AlignCenter);
	this->picture_->setWordWrap(true);
	this->picture_->setFrameShape(QFrame::StyledPanel);
	fixHeight(this->picture_, PICTURE_HEIGHT);
	layout->addWidget(this->picture_);

	if (this->options_.previewKind == PreviewKind::Skin) {
		QHBoxLayout* sizes = new QHBoxLayout();
		sizes->setSpacing(SPACE_2);
		sizes->addWidget(new QLabel("Widget size (px)", side));

		this->width_ = new QSpinBox(side);
		this->height_ = new QSpinBox(side);
		for (QSpinBox* box : { this->width_, this->height_ }) {
			box->setRange(1, MAX_SPIN);
			box->setValue(16);
			sizes->addWidget(box);
		}

		layout->addLayout(sizes);

		this->useDefaultSize_ = new QCheckBox("Use the size the skin is made for", side);
		this->useDefaultSize_->setChecked(true);
		layout->addWidget(this->useDefaultSize_);

		this->debugDraw_ = new QCheckBox("Show the pieces the skin is made of", side);
		layout->addWidget(this->debugDraw_);

		QHBoxLayout* stateRow = new QHBoxLayout();
		stateRow->setSpacing(SPACE_2);
		stateRow->addWidget(new QLabel("State", side));
		this->state_ = new QComboBox(side);
		this->state_->addItems({ "Normal", "Mouse over", "Pressed down", "Disabled" });
		this->state_->setToolTip("Only a button has a look for the mouse being over it, or for being pressed down.");
		stateRow->addWidget(this->state_, 1);
		layout->addLayout(stateRow);
		QObject::connect(this->state_, &QComboBox::currentIndexChanged, this, [this]() -> void { this->showPicture(); });

		QObject::connect(this->useDefaultSize_, &QCheckBox::toggled, this, [this]() -> void { this->showPicture(); });
		QObject::connect(this->debugDraw_, &QCheckBox::toggled, this, [this]() -> void { this->showPicture(); });
		QObject::connect(this->width_, &QSpinBox::valueChanged, this, [this]() -> void {
			// Changing the size by hand is saying that the skin is not to be drawn at its own size.
			if (this->width_->hasFocus())
				this->useDefaultSize_->setChecked(false);

			this->showPicture();
		});
		QObject::connect(this->height_, &QSpinBox::valueChanged, this, [this]() -> void {
			if (this->height_->hasFocus())
				this->useDefaultSize_->setChecked(false);

			this->showPicture();
		});
	} else {
		this->sampleText_ = new QLineEdit(side);
		this->sampleText_->setPlaceholderText("Text to draw");
		this->sampleText_->setText("The quick brown fox jumps over the lazy dog 0123456789");
		layout->addWidget(this->sampleText_);

		QObject::connect(this->sampleText_, &QLineEdit::textChanged, this, [this]() -> void { this->showPicture(); });
	}

	this->info_ = new QLabel(side);
	this->info_->setObjectName("PropertyDim");
	this->info_->setWordWrap(true);
	this->info_->setTextFormat(Qt::RichText);
	this->info_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	layout->addWidget(this->info_, 1);
}

const ui::ResourcePickerDialog::Entry* ui::ResourcePickerDialog::findEntry(const QString& name) const {
	const auto found = std::ranges::find(this->entries_, name, &Entry::name);
	return found == this->entries_.end() ? nullptr : &*found;
}

void ui::ResourcePickerDialog::fill() {
	const QString needle = this->search_->text().trimmed();
	const bool isOnlyFit = this->onlyFit_ && this->onlyFit_->isChecked();
	const bool isWithInternal = this->withInternal_ && this->withInternal_->isChecked();

	// What the user is looking at stays chosen while the filter changes.
	const QTreeWidgetItem* previous = this->list_->currentItem();
	const QString keep = previous ? previous->text(0) : this->current_;

	const QSignalBlocker blocker(this->list_);
	this->list_->clear();
	QTreeWidgetItem* toSelect = nullptr;
	QTreeWidgetItem* first = nullptr;

	for (const Entry& entry : this->entries_) {
		const bool isCurrent = entry.name == this->current_;
		if (!isCurrent) {
			if (entry.isInternal && !isWithInternal)
				continue;

			if (isOnlyFit && !entry.isFit)
				continue;
		}

		if (!needle.isEmpty()) {
			bool matches = entry.name.contains(needle, Qt::CaseInsensitive) || entry.source.contains(needle, Qt::CaseInsensitive);
			for (const QString& cell : entry.cells)
				matches = matches || cell.contains(needle, Qt::CaseInsensitive);

			if (!matches)
				continue;
		}

		QStringList texts = { entry.name };
		texts << entry.cells << entry.source;
		auto* item = new QTreeWidgetItem(this->list_, texts);
		if (entry.isInternal)
			item->setForeground(0, QColor(0x8B, 0x8F, 0x96));

		if (!entry.toolTip.isEmpty()) {
			for (int column = 1; column <= entry.cells.size(); ++column)
				item->setToolTip(column, entry.toolTip);
		}

		if (!first)
			first = item;

		if (entry.name == keep)
			toSelect = item;
	}

	QTreeWidgetItem* selected = toSelect ? toSelect : first;
	if (selected) {
		this->list_->setCurrentItem(selected);
		this->list_->scrollToItem(selected, QAbstractItemView::PositionAtCenter);
	}

	this->showPicture();
}

void ui::ResourcePickerDialog::showPicture() {
	if (!this->picture_)
		return;

	const QTreeWidgetItem* item = this->list_->currentItem();
	const Entry* entry = item ? this->findEntry(item->text(0)) : nullptr;
	if (!entry || !this->options_.provider) {
		this->picture_->setPixmap(QPixmap());
		this->picture_->setText("Nothing is chosen.");
		this->info_->clear();
		return;
	}

	QSize size;
	if (this->options_.previewKind == PreviewKind::Skin) {
		// A skin that has a size of its own starts at it.
		const bool isDefault = this->useDefaultSize_->isChecked() && entry->defaultSize.isValid();
		if (isDefault) {
			const QSignalBlocker widthBlocker(this->width_);
			const QSignalBlocker heightBlocker(this->height_);
			this->width_->setValue(entry->defaultSize.width());
			this->height_->setValue(entry->defaultSize.height());
		}

		size = QSize(this->width_->value(), this->height_->value());
	} else {
		// The size of the frame, so that the text is drawn as big as it is in the game.
		size = QSize(px(SIDE_WIDTH) - FRAME_BORDERS, px(PICTURE_HEIGHT) - FRAME_BORDERS);
	}

	const QString text = this->sampleText_ ? this->sampleText_->text() : QString();
	Picture picture = this->options_.provider(entry->name, size, text, this->state_ ? this->state_->currentIndex() : 0);
	this->info_->setText(picture.info);

	if (picture.image.isNull()) {
		this->picture_->setPixmap(QPixmap());
		this->picture_->setText(picture.error.isEmpty() ? QString("No picture.") : picture.error);
		return;
	}

	if (this->debugDraw_ && this->debugDraw_->isChecked()) {
		QPainter painter(&picture.image);
		painter.setRenderHint(QPainter::Antialiasing, false);
		painter.setPen(QPen(QColor(0x00, 0xFF, 0x00), 1));
		for (const QRect& part : picture.parts)
			painter.drawRect(part.adjusted(0, 0, -1, -1));

		painter.setPen(QPen(QColor(0xFF, 0x00, 0x00), 1));
		painter.drawRect(0, 0, picture.image.width() - 1, picture.image.height() - 1);
	}

	// A big picture is shrunk to the frame; a small one stays as it is, so that its pixels can be seen.
	QPixmap pixmap = QPixmap::fromImage(picture.image);
	const QSize frame = QSize(px(SIDE_WIDTH) - FRAME_BORDERS, px(PICTURE_HEIGHT) - FRAME_BORDERS);
	if (pixmap.width() > frame.width() || pixmap.height() > frame.height()) {
		pixmap = pixmap.scaled(frame, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	} else if (this->options_.previewKind == PreviewKind::Skin) {
		// A small skin is enlarged by whole pixels, up to what fits.
		const int factor = std::min({ MAX_ZOOM, frame.width() / pixmap.width(), frame.height() / pixmap.height() });
		if (factor > 1)
			pixmap = pixmap.scaled(pixmap.size() * factor, Qt::KeepAspectRatio, Qt::FastTransformation);
	}

	this->picture_->setPixmap(pixmap);
}

void ui::ResourcePickerDialog::choose() {
	const QTreeWidgetItem* item = this->list_->currentItem();
	if (!item)
		return;

	this->result_ = item->text(0).toStdString();
	this->accept();
}

bool ui::ResourcePickerDialog::eventFilter(QObject* watched, QEvent* event) {
	if (watched == this->search_ && event->type() == QEvent::KeyPress) {
		const auto* key = static_cast<QKeyEvent*>(event);
		switch (key->key()) {
		case Qt::Key_Down:
		case Qt::Key_Up:
		case Qt::Key_PageDown:
		case Qt::Key_PageUp:
			QCoreApplication::sendEvent(this->list_, event);
			return true;
		case Qt::Key_Return:
		case Qt::Key_Enter:
			this->choose();
			return true;
		case Qt::Key_Escape:
			this->reject();
			return true;
		default:
			break;
		}
	}

	return FramelessDialog::eventFilter(watched, event);
}

std::optional<std::string> ui::ResourcePickerDialog::pick(QWidget* parent, IconCache& icons, std::vector<Entry> entries, const QString& current, const Options& options) {
	ResourcePickerDialog dialog(parent, icons, std::move(entries), current, options);
	static_cast<void>(dialog.exec());
	return dialog.result_;
}
