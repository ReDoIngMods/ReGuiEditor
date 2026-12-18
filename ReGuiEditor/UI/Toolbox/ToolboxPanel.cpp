#include "ToolboxPanel.hpp"

#include <UI/Explorer/AddWidgetPopup.hpp>
#include <UI/Explorer/LayoutTreeModel.hpp>
#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <Editor/Document/Document.hpp>

#include <Scripting/LuaRuntime.hpp>

#include <QtCore/QMimeData>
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

	// Widgets, then UI Components, then every other category by name.
	const auto categoryRank = [](const std::string& category) -> int { return category == "Widgets" ? 0 : category == "UI Components" ? 1 : 2; };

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
	this->list_->setCurrentRow(-1);
	this->clearTool();
}
