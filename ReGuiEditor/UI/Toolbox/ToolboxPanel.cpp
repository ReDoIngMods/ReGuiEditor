#include "ToolboxPanel.hpp"

#include <UI/Explorer/AddWidgetPopup.hpp>
#include <UI/Explorer/LayoutTreeModel.hpp>
#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <Editor/Document/Document.hpp>

#include <Scripting/LuaRuntime.hpp>

#include <QtCore/QMimeData>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <string>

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

ui::ToolboxPanel::ToolboxPanel(editor::Document& document, IconCache& icons, scripting::LuaRuntime& lua, QWidget* parent) : QDockWidget("Toolbox", parent), document_(document), icons_(icons), lua_(lua) {
	this->setObjectName("ToolboxPanel");

	QWidget* body = new QWidget(this);
	QVBoxLayout* layout = new QVBoxLayout(body);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	QWidget* bar = new QWidget(body);
	bar->setObjectName("ExplorerFilterBar");
	QHBoxLayout* barLayout = new QHBoxLayout(bar);
	barLayout->setContentsMargins(SPACE_2, SPACE_1, SPACE_2, SPACE_1);
	barLayout->setSpacing(SPACE_1);

	this->search_ = new QLineEdit(bar);
	this->search_->setClearButtonEnabled(true);
	this->search_->setPlaceholderText("Search widgets");
	barLayout->addWidget(this->search_, 1);

	QPushButton* manage = new QPushButton("Addons", bar);
	manage->setToolTip("Turn addons on or off");
	barLayout->addWidget(manage);
	QObject::connect(manage, &QPushButton::clicked, this, [this]() -> void { Q_EMIT this->onManageAddonsRequested(); });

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
	this->list_->setMouseTracking(true);
	layout->addWidget(this->list_, 1);

	// The text under the list says what the widget under the mouse (or the picked one) is for, so that nothing has to be tried out to find out.
	this->hint_ = new QLabel(body);
	this->hint_->setObjectName("ToolboxHint");
	this->hint_->setWordWrap(true);
	this->hint_->setMargin(SPACE_2);
	this->hint_->setMinimumHeight(px(SPACE_4 * 4));
	this->hint_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	layout->addWidget(this->hint_);

	this->setWidget(body);
	this->showHint(nullptr);

	QObject::connect(this->list_, &QListWidget::itemEntered, this, [this](QListWidgetItem* item) -> void { this->showHint(item); });
	QObject::connect(this->list_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) -> void { this->showHint(item); });

	QObject::connect(this->search_, &QLineEdit::textChanged, this, [this]() -> void { this->fill(); });
	// A click picks the type and keeps it picked; clicking it again lets go of it.
	QObject::connect(this->list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) -> void {
		// A category header folds or opens its widgets.
		if (const QString header = item->data(AddWidgetPopup::HEADER_ROLE).toString(); !header.isEmpty()) {
			if (!this->folded_.erase(header))
				this->folded_.insert(header);

			this->applyFolds();
			return;
		}

		const QString type = item->data(AddWidgetPopup::TYPE_ROLE).toString();
		if (type.isEmpty())
			return;

		// A component has no place on the canvas: it goes straight into the selected widget.
		const auto info = std::ranges::find(this->types_, type.toStdString(), &editor::WidgetTypeInfo::type);
		if (info != this->types_.end() && info->isComponent) {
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
	this->lua_.onAddonsChanged.connect([this]() -> void { this->reload(); });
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

// One list. sm.regui's categories come first, as before; each addon that is on follows with its own sections.
void ui::ToolboxPanel::fill() {
	const std::vector<scripting::LuaRuntime::AddonInfo> addons = this->lua_.getAddons();

	const auto isAddonType = [&](const editor::WidgetTypeInfo& info) -> bool {
		return std::ranges::any_of(addons, [&](const scripting::LuaRuntime::AddonInfo& addon) -> bool { return addon.loaded && addon.id.toString() == info.mod; });
	};

	// What a type was not given a category for comes first, then the categories by name, and the UI components last, as they do not go on the canvas.
	const auto categoryRank = [](const std::string& category) -> int { return category == "Widgets" ? 0 : category == "UI Components" ? 2 : 1; };

	std::vector<editor::WidgetTypeInfo> shown;
	const auto append = [&](const auto& matches, const std::string& addonName) -> void {
		std::vector<std::string> categories;
		for (const editor::WidgetTypeInfo& info : this->types_) {
			if (matches(info) && std::ranges::find(categories, info.category) == categories.end())
				categories.push_back(info.category);
		}

		std::ranges::sort(categories, [&](const std::string& a, const std::string& b) -> bool {
			return categoryRank(a) != categoryRank(b) ? categoryRank(a) < categoryRank(b) : a < b;
		});

		for (const std::string& category : categories) {
			// An addon's default sections carry its name; its own categories read "<addon> - <category>".
			std::string heading = category;
			if (!addonName.empty())
				heading = category == "Widgets" ? addonName : category == "UI Components" ? addonName + " (UI Components)" : addonName + " - " + category;

			for (const editor::WidgetTypeInfo& info : this->types_) {
				if (info.category != category || !matches(info))
					continue;

				editor::WidgetTypeInfo copy = info;
				copy.category = heading;
				shown.push_back(std::move(copy));
			}
		}
	};

	append([&](const editor::WidgetTypeInfo& info) -> bool { return !isAddonType(info); }, std::string());

	for (const scripting::LuaRuntime::AddonInfo& addon : addons) {
		if (!addon.loaded)
			continue;

		const std::string id = addon.id.toString();
		append([&](const editor::WidgetTypeInfo& info) -> bool { return info.mod == id; }, addon.name);
	}

	AddWidgetPopup::fillList(*this->list_, this->icons_, shown, this->search_->text().trimmed());
	this->applyFolds();
	this->list_->setCurrentRow(-1);
	this->clearTool();
}

void ui::ToolboxPanel::applyFolds() {
	// A search shows what it found, whatever is folded.
	const bool isSearching = !this->search_->text().trimmed().isEmpty();

	QListWidgetItem* header = nullptr;
	int count = 0;
	bool isFolded = false;

	const auto finish = [&]() -> void {
		if (!header)
			return;

		const QString name = header->data(AddWidgetPopup::HEADER_ROLE).toString();
		header->setText(QString("%1  %2  (%3)").arg(QString(QChar(isFolded ? 0x25B8 : 0x25BE)), name).arg(count));
	};

	for (int row = 0; row < this->list_->count(); ++row) {
		QListWidgetItem* item = this->list_->item(row);
		if (item->data(AddWidgetPopup::HEADER_ROLE).isValid()) {
			finish();
			header = item;
			count = 0;
			isFolded = !isSearching && this->folded_.contains(item->data(AddWidgetPopup::HEADER_ROLE).toString());
			continue;
		}

		++count;
		item->setHidden(isFolded);
	}

	finish();
}

void ui::ToolboxPanel::showHint(const QListWidgetItem* item) {
	const QString description = item ? item->data(AddWidgetPopup::DESCRIPTION_ROLE).toString() : QString();
	if (description.isEmpty()) {
		this->hint_->setText("Hover a widget to see what it is for. Click one, then drag on the canvas to draw it.");
		this->hint_->setEnabled(false);
		return;
	}

	this->hint_->setText(QString("<b>%1</b><br>%2").arg(item->text().toHtmlEscaped(), description.toHtmlEscaped()));
	this->hint_->setEnabled(true);
}
