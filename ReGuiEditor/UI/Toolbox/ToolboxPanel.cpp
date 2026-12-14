#include "ToolboxPanel.hpp"

#include <UI/Explorer/AddWidgetPopup.hpp>
#include <UI/Explorer/LayoutTreeModel.hpp>
#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <Editor/Document/Document.hpp>

#include <QtCore/QMimeData>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>

QMimeData* ui::ToolboxList::mimeData(const QList<QListWidgetItem*>& items) const {
	for (const QListWidgetItem* item : items) {
		const QString type = item->data(AddWidgetPopup::TYPE_ROLE).toString();
		if (type.isEmpty())
			continue;

		QMimeData* data = new QMimeData();
		data->setData(LayoutTreeModel::TYPE_MIME_TYPE, type.toUtf8());
		return data;
	}

	return nullptr;
}

ui::ToolboxPanel::ToolboxPanel(editor::Document& document, IconCache& icons, QWidget* parent) : QDockWidget("Toolbox", parent), document_(document), icons_(icons) {
	this->setObjectName("ToolboxPanel");

	QWidget* body = new QWidget(this);
	QVBoxLayout* layout = new QVBoxLayout(body);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	QWidget* bar = new QWidget(body);
	bar->setObjectName("ExplorerFilterBar");
	QVBoxLayout* barLayout = new QVBoxLayout(bar);
	barLayout->setContentsMargins(SPACE_2, SPACE_1, SPACE_2, SPACE_1);

	this->search_ = new QLineEdit(bar);
	this->search_->setClearButtonEnabled(true);
	this->search_->setPlaceholderText("Search widgets");
	barLayout->addWidget(this->search_);
	layout->addWidget(bar);

	this->list_ = new ToolboxList(body);
	this->list_->setObjectName("ToolboxList");
	this->list_->setFrameShape(QFrame::NoFrame);
	this->list_->setIconSize(QSize(20, 20));
	this->list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	this->list_->setDragEnabled(true);
	this->list_->setDragDropMode(QAbstractItemView::DragOnly);
	this->list_->setDefaultDropAction(Qt::CopyAction);
	this->list_->setToolTip("Pick a widget, then press and drag on the canvas to draw it. You can also drag it onto the Explorer or the canvas.");
	layout->addWidget(this->list_, 1);

	this->setWidget(body);

	QObject::connect(this->search_, &QLineEdit::textChanged, this, [this]() -> void { this->fill(); });
	// A click picks the type and keeps it picked; clicking it again lets go of it.
	QObject::connect(this->list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) -> void {
		const QString type = item->data(AddWidgetPopup::TYPE_ROLE).toString();
		if (type.isEmpty())
			return;

		// A component has no place on the canvas: it goes straight into the selected widget.
		const auto info = std::ranges::find(this->types_, type.toStdString(), &editor::WidgetTypeInfo::type);
		if (info != this->types_.end() && info->category != "Widgets") {
			this->clearTool();
			this->list_->clearSelection();
			this->list_->setCurrentRow(-1);
			Q_EMIT this->onInsertRequested(type);
			return;
		}

		if (type == this->tool_) {
			this->clearTool();
			return;
		}

		this->tool_ = type;
		Q_EMIT this->onToolChanged(type);
	});

	this->document_.onLoaded.connect([this]() -> void { this->reload(); });
	this->reload();
}

void ui::ToolboxPanel::clearTool() {
	if (this->tool_.isEmpty())
		return;

	this->tool_.clear();
	this->list_->clearSelection();
	this->list_->setCurrentRow(-1);
	Q_EMIT this->onToolChanged(QString());
}

void ui::ToolboxPanel::reload() {
	this->types_ = this->document_.getCreatableWidgetTypes();
	this->fill();
}

void ui::ToolboxPanel::fill() {
	AddWidgetPopup::fillList(*this->list_, this->icons_, this->types_, this->search_->text().trimmed());
	this->list_->setCurrentRow(-1);
	this->clearTool();
}
