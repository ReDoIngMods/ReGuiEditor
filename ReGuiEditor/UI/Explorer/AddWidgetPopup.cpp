#include "AddWidgetPopup.hpp"

#include "TreeRowDelegate.hpp"

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QEvent>
#include <QtGui/QColor>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QScreen>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <utility>

ui::AddWidgetPopup::AddWidgetPopup(IconCache& icons, std::vector<editor::WidgetTypeInfo> types, std::function<void(const std::string&)> onChosen, QWidget* parent)
	: QFrame(parent, Qt::Popup), icons_(icons), types_(std::move(types)), onChosen_(std::move(onChosen)) {
	this->setObjectName("AddWidgetPopup");
	this->setAttribute(Qt::WA_DeleteOnClose);
	fixWidth(this, POPUP_WIDTH);

	this->search_ = new QLineEdit(this);
	this->search_->setPlaceholderText("Search widgets");
	this->search_->setClearButtonEnabled(true);
	this->search_->installEventFilter(this);

	this->list_ = new QListWidget(this);
	this->list_->setObjectName("AddWidgetList");
	this->list_->setFrameShape(QFrame::NoFrame);
	this->list_->setFocusPolicy(Qt::NoFocus);
	this->list_->setIconSize(QSize(ICON_SIZE, ICON_SIZE));
	this->list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	fixHeight(this->list_, LIST_HEIGHT);

	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->setContentsMargins(SPACE_1, SPACE_1, SPACE_1, SPACE_1);
	layout->setSpacing(SPACE_1);
	layout->addWidget(this->search_);
	layout->addWidget(this->list_);

	QObject::connect(this->search_, &QLineEdit::textChanged, this, [this]() -> void { this->fill(); });
	QObject::connect(this->list_, &QListWidget::itemClicked, this, [this]() -> void { this->choose(); });

	this->fill();
	this->search_->setFocus();
}

void ui::AddWidgetPopup::fillList(QListWidget& list, IconCache& icons, const std::vector<editor::WidgetTypeInfo>& types, const QString& needle) {
	list.clear();

	QString category;
	for (const editor::WidgetTypeInfo& info : types) {
		const QString name = QString::fromStdString(info.displayName);
		if (!needle.isEmpty() && !name.contains(needle, Qt::CaseInsensitive))
			continue;

		const QString section = QString::fromStdString(info.category);
		if (section != category) {
			category = section;

			// A header can be clicked (the toolbox folds the category), but never picked.
			QListWidgetItem* header = new QListWidgetItem(category, &list);
			header->setFlags(Qt::ItemIsEnabled);
			header->setData(HEADER_ROLE, category);
			header->setForeground(QColor(0x8B, 0x8F, 0x96));
			QFont font = header->font();
			font.setBold(true);
			header->setFont(font);
		}

		QListWidgetItem* item = new QListWidgetItem(icons.icon(TreeRowDelegate::glyphPath(name), ICON_SIZE, TreeRowDelegate::glyphColor(name)), name, &list);
		item->setData(TYPE_ROLE, QString::fromStdString(info.type));
		item->setData(DESCRIPTION_ROLE, QString::fromStdString(info.description));
		if (!info.description.empty())
			item->setToolTip(QString::fromStdString(info.description));
	}

	for (int row = 0; row < list.count(); ++row) {
		if (list.item(row)->flags() & Qt::ItemIsSelectable) {
			list.setCurrentRow(row);
			break;
		}
	}
}

void ui::AddWidgetPopup::fill() {
	fillList(*this->list_, this->icons_, this->types_, this->search_->text().trimmed());
}

void ui::AddWidgetPopup::selectNext(int step) {
	int row = this->list_->currentRow();
	while (true) {
		row += step;
		if (row < 0 || row >= this->list_->count())
			return;

		if (this->list_->item(row)->flags() & Qt::ItemIsSelectable) {
			this->list_->setCurrentRow(row);
			return;
		}
	}
}

void ui::AddWidgetPopup::choose() {
	const QListWidgetItem* item = this->list_->currentItem();
	if (!item || !(item->flags() & Qt::ItemIsSelectable))
		return;

	const std::string type = item->data(TYPE_ROLE).toString().toStdString();
	const std::function<void(const std::string&)> onChosen = std::move(this->onChosen_);

	this->close();
	if (onChosen)
		onChosen(type);
}

bool ui::AddWidgetPopup::eventFilter(QObject* watched, QEvent* event) {
	if (watched == this->search_ && event->type() == QEvent::KeyPress) {
		switch (static_cast<QKeyEvent*>(event)->key()) {
		case Qt::Key_Down:
			this->selectNext(1);
			return true;
		case Qt::Key_Up:
			this->selectNext(-1);
			return true;
		case Qt::Key_Return:
		case Qt::Key_Enter:
			this->choose();
			return true;
		default:
			break;
		}
	}

	return QFrame::eventFilter(watched, event);
}

void ui::AddWidgetPopup::open(QWidget* parent, IconCache& icons, std::vector<editor::WidgetTypeInfo> types, const QPoint& globalPosition, std::function<void(const std::string&)> onChosen) {
	AddWidgetPopup* popup = new AddWidgetPopup(icons, std::move(types), std::move(onChosen), parent);
	popup->adjustSize();

	QPoint position = globalPosition;
	if (const QScreen* screen = QGuiApplication::screenAt(globalPosition)) {
		const QRect area = screen->availableGeometry();
		position.setX(std::clamp(position.x(), area.left(), std::max(area.left(), area.right() - popup->width())));
		position.setY(std::clamp(position.y(), area.top(), std::max(area.top(), area.bottom() - popup->height())));
	}

	popup->move(position);
	popup->show();
}
