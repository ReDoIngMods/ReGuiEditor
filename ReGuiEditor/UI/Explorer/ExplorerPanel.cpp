#include "ExplorerPanel.hpp"

#include "AddWidgetPopup.hpp"
#include "LayoutFilterProxy.hpp"
#include "LayoutTreeModel.hpp"
#include "TreeRowDelegate.hpp"

#include <Editor/Document/Document.hpp>

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Workbench/Menus.hpp>

#include <QtCore/QItemSelectionModel>
#include <QtGui/QAction>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QVBoxLayout>
#include <map>
#include <string>
#include <vector>

ui::ExplorerPanel::ExplorerPanel(editor::Document& document, Menus& menus, IconCache& icons, QWidget* parent) : QDockWidget("Explorer", parent), document_(document), menus_(menus), icons_(icons) {
	this->setObjectName("ExplorerPanel");

	this->buildUi();
	this->connectSignals();

	this->onTreeChanged();
}

void ui::ExplorerPanel::buildUi() {
	QWidget* body = new QWidget(this);
	QVBoxLayout* layout = new QVBoxLayout(body);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	QWidget* bar = new QWidget(body);
	bar->setObjectName("ExplorerFilterBar");
	QHBoxLayout* toolbar = new QHBoxLayout(bar);
	toolbar->setContentsMargins(SPACE_2, SPACE_1, SPACE_2, SPACE_1);
	toolbar->setSpacing(SPACE_1);

	this->filterEdit_ = new QLineEdit(bar);
	this->filterEdit_->setClearButtonEnabled(true);
	this->filterEdit_->setPlaceholderText("Filter workspace");
	toolbar->addWidget(this->filterEdit_, 1);

	layout->addWidget(bar);

	this->model_ = new LayoutTreeModel(this->document_, this);
	this->proxy_ = new LayoutFilterProxy(this);
	this->proxy_->setSourceModel(this->model_);

	this->view_ = new QTreeView(body);
	this->view_->setModel(this->proxy_);
	this->view_->setItemDelegate(new TreeRowDelegate(this->icons_, this->view_));
	this->view_->setHeaderHidden(true);
	this->view_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	this->view_->setUniformRowHeights(true);
	this->view_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	this->view_->setSelectionMode(QAbstractItemView::ExtendedSelection);
	this->view_->setDragEnabled(true);
	this->view_->setAcceptDrops(true);
	this->view_->setDropIndicatorShown(true);
	this->view_->setDragDropMode(QAbstractItemView::DragDrop);
	this->view_->setDefaultDropAction(Qt::MoveAction);
	this->view_->setContextMenuPolicy(Qt::CustomContextMenu);
	this->view_->setAlternatingRowColors(false);
	this->view_->setFrameShape(QFrame::NoFrame);
	this->view_->setIndentation(SPACE_4);
	this->view_->setMouseTracking(true);
	this->view_->setObjectName("ExplorerTree");

	this->emptyLabel_ = new QLabel(body);
	this->emptyLabel_->setAlignment(Qt::AlignCenter);
	this->emptyLabel_->setWordWrap(true);
	this->emptyLabel_->setTextFormat(Qt::RichText);
	this->emptyLabel_->setMargin(SPACE_4);
	this->emptyLabel_->setContextMenuPolicy(Qt::CustomContextMenu);
	this->emptyLabel_->setEnabled(false);

	this->stack_ = new QStackedWidget(body);
	this->stack_->addWidget(this->view_);
	this->stack_->addWidget(this->emptyLabel_);
	layout->addWidget(this->stack_, 1);

	this->setWidget(body);
}

void ui::ExplorerPanel::connectSignals() {
	QObject::connect(this->filterEdit_, &QLineEdit::textChanged, this, [this](const QString& text) -> void {
		this->onFilterChanged(text);
	});

	QObject::connect(this->view_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() -> void {
		this->onViewSelectionChanged();
	});

	QObject::connect(this->view_, &QTreeView::expanded, this, [this](const QModelIndex& index) -> void {
		if (this->restoringExpansion_ || this->proxy_->hasFilter())
			return;

		if (const std::optional<base::Uuid> id = this->model_->idFor(this->proxy_->mapToSource(index)))
			this->collapsed_.erase(*id);
	});

	QObject::connect(this->view_, &QTreeView::collapsed, this, [this](const QModelIndex& index) -> void {
		if (this->restoringExpansion_ || this->proxy_->hasFilter())
			return;

		if (const std::optional<base::Uuid> id = this->model_->idFor(this->proxy_->mapToSource(index)))
			this->collapsed_.insert(*id);
	});

	QObject::connect(this->view_, &QWidget::customContextMenuRequested, this, [this](const QPoint& position) -> void {
		this->showContextMenu(position);
	});

	QObject::connect(this->emptyLabel_, &QWidget::customContextMenuRequested, this, [this](const QPoint& position) -> void {
		this->showRootContextMenu(this->emptyLabel_->mapToGlobal(position));
	});

	this->document_.onTreeChanged.connect([this]() -> void {
		this->onTreeChanged();
	});

	this->document_.getSelection().onChanged.connect([this]() -> void {
		this->syncSelectionFromDocument(true);
	});
}

void ui::ExplorerPanel::onTreeChanged() {
	this->syncingSelection_ = true;

	this->model_->reload();
	this->applyExpansion();

	this->syncingSelection_ = false;

	this->syncSelectionFromDocument(false);
	this->updatePage();
}

void ui::ExplorerPanel::onFilterChanged(const QString& text) {
	this->syncingSelection_ = true;

	this->proxy_->setFilterText(text);
	this->applyExpansion();

	this->syncingSelection_ = false;

	this->syncSelectionFromDocument(false);
	this->updatePage();
}

void ui::ExplorerPanel::onViewSelectionChanged() {
	if (this->syncingSelection_)
		return;

	// The row the user clicked last, which is the primary widget, goes first.
	std::vector<base::Uuid> ids;
	const QModelIndex current = this->view_->selectionModel()->currentIndex();
	const auto add = [&](const QModelIndex& index) -> void {
		if (const std::optional<base::Uuid> id = this->model_->idFor(this->proxy_->mapToSource(index)))
			ids.push_back(*id);
	};

	if (current.isValid() && this->view_->selectionModel()->isSelected(current))
		add(current);

	for (const QModelIndex& index : this->view_->selectionModel()->selectedRows()) {
		if (index != current)
			add(index);
	}

	this->syncingSelection_ = true;
	this->document_.getSelection().setMany(ids);
	this->syncingSelection_ = false;
}

void ui::ExplorerPanel::applyExpansion() {
	this->restoringExpansion_ = true;

	this->view_->expandAll();
	if (!this->proxy_->hasFilter()) {
		for (const base::Uuid& id : this->collapsed_) {
			const QModelIndex index = this->proxy_->mapFromSource(this->model_->indexForId(id));
			if (index.isValid())
				this->view_->collapse(index);
		}
	}

	this->restoringExpansion_ = false;
}

void ui::ExplorerPanel::syncSelectionFromDocument(bool scrollToSelection) {
	if (this->syncingSelection_)
		return;

	this->syncingSelection_ = true;

	QModelIndex primary;
	this->view_->selectionModel()->clear();
	for (const base::Uuid& id : this->document_.getSelection().getIds()) {
		const QModelIndex index = this->proxy_->mapFromSource(this->model_->indexForId(id));
		if (!index.isValid())
			continue;

		if (!primary.isValid()) {
			primary = index;
			this->view_->selectionModel()->setCurrentIndex(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
		} else {
			this->view_->selectionModel()->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
		}
	}

	if (primary.isValid() && scrollToSelection)
		this->view_->scrollTo(primary);

	this->syncingSelection_ = false;
}

void ui::ExplorerPanel::updatePage() {
	const std::optional<editor::LayoutTreeNode>& tree = this->document_.getLayoutTree();

	QString title;
	QString hint;
	if (!tree) {
		title = "No layout loaded";
		hint = "Open one from File &gt; Open Layout.";
	} else if (this->proxy_->rowCount() == 0) {
		title = "No widget matches the filter.";
	}

	if (title.isEmpty()) {
		this->stack_->setCurrentWidget(this->view_);
		return;
	}

	this->emptyLabel_->setText(hint.isEmpty() ? title : QString("<b>%1</b><br>%2").arg(title, hint));
	this->stack_->setCurrentWidget(this->emptyLabel_);
}

void ui::ExplorerPanel::openAddWidgetPopup(const base::Uuid& parentId, const QPoint& globalPosition) {
	AddWidgetPopup::open(this, this->icons_, this->document_.getCreatableWidgetTypes(parentId), globalPosition, [this, parentId](const std::string& type) -> void {
		static_cast<void>(this->document_.createWidget(parentId, type));
	});
}

void ui::ExplorerPanel::addWidget() {
	const std::optional<base::Uuid> parentId = this->document_.getDefaultParentId();
	if (!parentId)
		return;

	const QPoint center = this->window()->geometry().center();
	this->openAddWidgetPopup(*parentId, QPoint(center.x() - px(144), center.y() - px(180)));
}

void ui::ExplorerPanel::renameSelected() {
	const std::optional<base::Uuid>& selected = this->document_.getSelection().getId();
	if (!selected)
		return;

	const QModelIndex index = this->proxy_->mapFromSource(this->model_->indexForId(*selected));
	if (!index.isValid())
		return;

	this->raise();
	this->view_->setFocus();
	this->view_->scrollTo(index);
	this->view_->edit(index);
}

void ui::ExplorerPanel::fillCreateMenu(QMenu& menu, const base::Uuid& parentId) {
	const std::vector<editor::WidgetTypeInfo> types = this->document_.getCreatableWidgetTypes(parentId);
	if (types.empty()) {
		menu.addAction("No widget types")->setEnabled(false);
		return;
	}

	// Plain widgets are listed in the menu itself, every other category in a submenu of its own.
	std::map<std::string, QMenu*> submenus;
	for (const editor::WidgetTypeInfo& widgetType : types) {
		QMenu* target = &menu;
		if (widgetType.category != "Widgets") {
			QMenu*& submenu = submenus[widgetType.category];
			if (!submenu)
				submenu = menu.addMenu(QString::fromStdString(widgetType.category));

			target = submenu;
		}

		QAction* action = target->addAction(QString::fromStdString(widgetType.displayName));
		QObject::connect(action, &QAction::triggered, this, [this, parentId, type = widgetType.type]() -> void {
			static_cast<void>(this->document_.createWidget(parentId, type));
		});
	}
}

void ui::ExplorerPanel::showContextMenu(const QPoint& viewportPosition) {
	if (!this->document_.getLayoutTree())
		return;

	const QModelIndex index = this->view_->indexAt(viewportPosition);
	if (!index.isValid()) {
		this->view_->clearSelection(); // so Paste goes to the root
		this->showRootContextMenu(this->view_->viewport()->mapToGlobal(viewportPosition));
		return;
	}

	this->view_->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);

	const std::optional<base::Uuid> rowId = this->model_->idFor(this->proxy_->mapToSource(index));
	if (!rowId)
		return;

	QMenu menu(this);
	QObject::connect(menu.addAction("Add Widget..."), &QAction::triggered, this, [this, rowId, position = this->view_->viewport()->mapToGlobal(viewportPosition)]() -> void {
		this->openAddWidgetPopup(*rowId, position);
	});
	this->fillCreateMenu(*menu.addMenu("Create"), *rowId);
	menu.addSeparator();

	for (const char* commandId : { "edit.cut", "edit.copy", "edit.paste" }) {
		if (QAction* action = this->menus_.actionFor(commandId))
			menu.addAction(action);
	}

	menu.addSeparator();
	if (QAction* action = this->menus_.actionFor("edit.rename"))
		menu.addAction(action);

	if (QAction* action = this->menus_.actionFor("edit.delete"))
		menu.addAction(action);

	this->menus_.refresh();
	menu.exec(this->view_->viewport()->mapToGlobal(viewportPosition));
}

void ui::ExplorerPanel::showRootContextMenu(const QPoint& globalPosition) {
	if (!this->document_.getLayoutTree())
		return;

	QMenu menu(this);
	QObject::connect(menu.addAction("Add Widget..."), &QAction::triggered, this, [this, globalPosition]() -> void {
		this->openAddWidgetPopup(this->model_->getRootId(), globalPosition);
	});
	this->fillCreateMenu(*menu.addMenu("Create"), this->model_->getRootId());

	if (QAction* action = this->menus_.actionFor("edit.paste"))
		menu.addAction(action);

	this->menus_.refresh();
	menu.exec(globalPosition);
}
