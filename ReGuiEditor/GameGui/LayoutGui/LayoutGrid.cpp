#include "LayoutGrid.hpp"

#include "LayoutGuiInstance.hpp"

#include <GameGui/Containers/ContainerRegistry.hpp>
#include <GameGui/Widgets/ItemIcons.hpp>

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONObject.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_ImageBox.h>
#include <MyGui/MyGUI_LayoutManager.h>
#include <MyGui/MyGUI_TextBox.h>
#include <MyGui/MyGUI_Widget.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <string>
#include <utility>

constexpr auto ICON_PARTS = std::to_array<const char*>({ "ItemIcon", "Icon" });
constexpr auto QUANTITY_PARTS = std::to_array<const char*>({ "ItemCount", "Quantity" });
constexpr auto DECORATION_PARTS = std::to_array<const char*>({ "HighlightItemIcon", "ItemType", "KeyItem", "DraggedItemIcon" });

constexpr const char* ITEM_ID_KEY = "itemId";
constexpr const char* QUANTITY_KEY = "quantity";

const MyGUI::Colour ENOUGH_COLOUR(1.0f, 1.0f, 1.0f);
const MyGUI::Colour MISSING_COLOUR(1.0f, 0.3f, 0.3f);

gamegui::LayoutGrid::LayoutGrid(LayoutGuiInstance& gui, MyGUI::ItemBox* box, ContainerRegistry& registry, std::string name, std::string prefix) :
	gui_(gui),
	box_(box),
	registry_(registry),
	name_(std::move(name)),
	prefix_(std::move(prefix)) {

	this->box_->requestCreateWidgetItem = MyGUI::newDelegate(this, &LayoutGrid::onRequestCreate);
	this->box_->requestCoordItem = MyGUI::newDelegate(this, &LayoutGrid::onRequestCoord);
	this->box_->requestDrawItem = MyGUI::newDelegate(this, &LayoutGrid::onUpdate);
	this->box_->eventSelectItemAccept += MyGUI::newDelegate(this, &LayoutGrid::onSelect);
	this->box_->eventStartDrag += MyGUI::newDelegate(this, &LayoutGrid::onStartDrag);
	this->box_->eventRequestDrop += MyGUI::newDelegate(this, &LayoutGrid::onRequestDrop);
	this->box_->eventDropResult += MyGUI::newDelegate(this, &LayoutGrid::onDropResult);

	const int cell = this->gui_.toPixels(CONTAINER_CELL_SIZE);
	this->cellSize_ = MyGUI::IntSize(cell, cell);

	// The scroll bar next to the box takes the place of the box's own.
	this->box_->setVisibleVScroll(false);
	this->box_->setVisibleHScroll(false);
}

gamegui::LayoutGrid::~LayoutGrid() {
	this->box_->requestCreateWidgetItem.clear();
	this->box_->requestCoordItem.clear();
	this->box_->requestDrawItem.clear();
	this->box_->eventSelectItemAccept -= MyGUI::newDelegate(this, &LayoutGrid::onSelect);
	this->box_->eventStartDrag -= MyGUI::newDelegate(this, &LayoutGrid::onStartDrag);
	this->box_->eventRequestDrop -= MyGUI::newDelegate(this, &LayoutGrid::onRequestDrop);
	this->box_->eventDropResult -= MyGUI::newDelegate(this, &LayoutGrid::onDropResult);

	if (this->scrollBar_)
		this->scrollBar_->eventScrollChangePosition -= MyGUI::newDelegate(this, &LayoutGrid::onScroll);
}

MyGUI::Widget* gamegui::LayoutGrid::findPart(MyGUI::Widget* cell, const char* name) const {
	return cell->findWidget(this->prefix_ + name);
}

void gamegui::LayoutGrid::hidePart(MyGUI::Widget* cell, const char* name) const {
	if (MyGUI::Widget* part = this->findPart(cell, name))
		part->setVisible(false);
}

void gamegui::LayoutGrid::setPartText(MyGUI::Widget* cell, const char* name, const std::string& text) const {
	MyGUI::Widget* part = this->findPart(cell, name);
	MyGUI::TextBox* box = part ? part->castType<MyGUI::TextBox>(false) : nullptr;
	if (box)
		box->setCaption(text);
}

void gamegui::LayoutGrid::bindButtons(MyGUI::Widget* widget) {
	if (MyGUI::Button* button = widget->castType<MyGUI::Button>(false))
		button->eventMouseButtonClick += MyGUI::newDelegate(this, &LayoutGrid::onCellButton);

	for (size_t index = 0; index < widget->getChildCount(); ++index)
		this->bindButtons(widget->getChildAt(index));
}

gamegui::Container* gamegui::LayoutGrid::resolveSlot(size_t index, int& slot) const {
	for (const int id : this->containerIds_) {
		Container* container = this->registry_.find(id);
		if (!container)
			continue;

		if (index < container->slots.size()) {
			slot = static_cast<int>(index);
			return container;
		}

		index -= container->slots.size();
	}

	return nullptr;
}

size_t gamegui::LayoutGrid::countSlots() const {
	size_t count = 0;
	for (const int id : this->containerIds_) {
		if (const Container* container = this->registry_.find(id))
			count += container->slots.size();
	}

	return count;
}

size_t gamegui::LayoutGrid::computeState() const {
	size_t state = 0;
	for (const int id : this->containerIds_) {
		if (const Container* container = this->registry_.find(id))
			state = state * 31 + container->revision * 7 + container->slots.size();
	}

	return state;
}

int gamegui::LayoutGrid::countItems(const base::Uuid& uuid) const {
	int total = 0;
	for (const int id : this->containerIds_) {
		if (const Container* container = this->registry_.find(id))
			total += this->registry_.getTotalQuantity(*container, uuid);
	}

	return total;
}

void gamegui::LayoutGrid::fillContainerCell(MyGUI::Widget* cell, size_t index) const {
	int slot = 0;
	const Container* container = this->resolveSlot(index, slot);
	const ContainerItem* item = container ? &container->slots[static_cast<size_t>(slot)] : nullptr;
	const bool hasItem = item && !item->isEmpty();

	for (const char* name : DECORATION_PARTS)
		this->hidePart(cell, name);

	if (MyGUI::Widget* part = this->findPart(cell, "ItemIcon")) {
		if (MyGUI::ImageBox* icon = part->castType<MyGUI::ImageBox>(false)) {
			if (hasItem)
				ItemIcons::show(icon, item->uuid);
			else
				icon->setVisible(false);
		}
	}

	this->setPartText(cell, "ItemCount", hasItem && item->quantity > 1 ? std::to_string(item->quantity) : std::string());
}

void gamegui::LayoutGrid::fillCustomCell(MyGUI::Widget* cell, size_t index) const {
	const base::JSONValue empty;
	const base::JSONValue& data = index < this->items_.size() ? this->items_[index] : empty;
	const bool hasData = data.isType(base::JSONType::Object);

	for (size_t child = 0; child < cell->getChildCount(); ++child)
		cell->getChildAt(child)->setVisible(hasData);

	if (!hasData)
		return;

	const std::optional<base::Uuid> uuid = base::Uuid::fromString(data[ITEM_ID_KEY].getOr(""));

	for (const char* name : ICON_PARTS) {
		MyGUI::Widget* part = this->findPart(cell, name);
		MyGUI::ImageBox* icon = part ? part->castType<MyGUI::ImageBox>(false) : nullptr;
		if (icon && uuid)
			ItemIcons::show(icon, *uuid);
	}

	// The quantity is what is needed; with a container to count against, it reads "have/needed" and turns red when short.
	const int needed = data[QUANTITY_KEY].getOr(0);
	const bool isCounting = !this->containerIds_.empty();

	for (const char* name : QUANTITY_PARTS) {
		MyGUI::Widget* part = this->findPart(cell, name);
		MyGUI::TextBox* text = part ? part->castType<MyGUI::TextBox>(false) : nullptr;
		if (!text)
			continue;

		if (isCounting && uuid) {
			const int have = this->countItems(*uuid);
			text->setCaption(std::to_string(have) + "/" + std::to_string(needed));
			text->setTextColour(have < needed ? MISSING_COLOUR : ENOUGH_COLOUR);
		} else if (data.isType(base::JSONType::Object) && !data[QUANTITY_KEY].isType(base::JSONType::None)) {
			text->setCaption(std::to_string(needed));
		}
	}

	// Any other field goes to the widget of the same name: a text, a number, or whether it is shown.
	for (const auto& [key, value] : data.as<base::JSONObject>()) {
		if (key == ITEM_ID_KEY || key == QUANTITY_KEY || key.empty())
			continue;

		std::string capitalised = key;
		capitalised[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(capitalised[0])));

		MyGUI::Widget* part = cell->findWidget(this->prefix_ + capitalised);
		if (!part)
			part = cell->findWidget(this->prefix_ + key);
		if (!part)
			continue;

		if (value.isType(base::JSONType::Boolean)) {
			part->setVisible(value.getOr(false));
		} else if (MyGUI::TextBox* text = part->castType<MyGUI::TextBox>(false)) {
			if (const std::string* string = value.get<std::string>())
				text->setCaption(*string);
			else if (value.isType(base::JSONType::Integer))
				text->setCaption(std::to_string(value.getOr(0)));
			else if (value.isType(base::JSONType::FloatingPoint))
				text->setCaption(std::to_string(value.getOr(0.0)));
		}
	}
}

void gamegui::LayoutGrid::rebuild() {
	size_t count = 0;
	if (this->mode_ == Mode::Container) {
		count = this->countSlots();

		this->shownState_ = this->computeState();
		this->shownSlots_ = count;
	} else {
		count = this->items_.size();
	}

	this->box_->removeAllItems();
	for (size_t index = 0; index < count; ++index)
		this->box_->addItem(index, false);

	this->box_->redrawAllItems();
}

void gamegui::LayoutGrid::syncScrollBar() {
	if (!this->scrollBar_)
		return;

	// The cells fill the box row by row.
	const MyGUI::IntSize view = this->box_->getClientCoord().size();
	const int columns = std::max(view.width / std::max(this->cellSize_.width, 1), 1);
	const int rows = (static_cast<int>(this->box_->getItemCount()) + columns - 1) / columns;
	const int hidden = std::max(rows * this->cellSize_.height - view.height, 0);
	const size_t range = static_cast<size_t>(hidden) + 1;
	if (this->scrollBar_->getScrollRange() != range)
		this->scrollBar_->setScrollRange(range);

	const size_t position = static_cast<size_t>(std::clamp(-this->box_->getViewOffset().top, 0, hidden));
	if (this->scrollBar_->getScrollPosition() != position)
		this->scrollBar_->setScrollPosition(position);
}

void gamegui::LayoutGrid::bindContainers(std::vector<int> containerIds) {
	this->containerIds_ = std::move(containerIds);

	// A grid of items of its own only counts against the container.
	if (this->mode_ == Mode::Custom) {
		this->box_->redrawAllItems();
		return;
	}

	this->rebuild();
}

void gamegui::LayoutGrid::makeCustom(const std::string& layout, int itemWidth, int itemHeight, int itemCount) {
	this->mode_ = Mode::Custom;
	this->cellLayout_ = layout;
	this->cellSize_ = MyGUI::IntSize(this->gui_.toPixels(static_cast<float>(itemWidth)), this->gui_.toPixels(static_cast<float>(itemHeight)));
	this->items_.assign(static_cast<size_t>(std::max(itemCount, 0)), base::JSONValue());

	this->rebuild();
}

void gamegui::LayoutGrid::setItem(int index, base::JSONValue data) {
	if (this->mode_ != Mode::Custom || index < 0)
		return;

	const size_t position = static_cast<size_t>(index);
	const bool grows = position >= this->items_.size();
	if (grows)
		this->items_.resize(position + 1);

	this->items_[position] = std::move(data);

	if (grows)
		this->rebuild();
	else
		this->box_->redrawItemAt(position);
}

void gamegui::LayoutGrid::clear() {
	if (this->mode_ != Mode::Custom)
		return;

	for (base::JSONValue& item : this->items_)
		item = base::JSONValue();

	this->box_->redrawAllItems();
}

void gamegui::LayoutGrid::setScrollBar(MyGUI::ScrollBar* bar) {
	this->scrollBar_ = bar;
	bar->eventScrollChangePosition += MyGUI::newDelegate(this, &LayoutGrid::onScroll);
}

void gamegui::LayoutGrid::frame() {
	if (this->mode_ == Mode::Container) {
		if (this->countSlots() != this->shownSlots_)
			this->rebuild();
		else if (const size_t state = this->computeState(); state != this->shownState_) {
			this->shownState_ = state;
			this->box_->redrawAllItems();
		}
	}

	this->syncScrollBar();
}

void gamegui::LayoutGrid::onRequestCreate(MyGUI::ItemBox* sender, MyGUI::Widget* item) {
	(void)sender;

	(void)MyGUI::LayoutManager::getInstance().loadLayout(this->cellLayout_, this->prefix_, item);

	if (this->mode_ == Mode::Custom)
		this->bindButtons(item);
}

void gamegui::LayoutGrid::onRequestCoord(MyGUI::ItemBox* sender, MyGUI::IntCoord& coord, bool drag) {
	(void)sender;
	(void)drag;

	coord.width = this->cellSize_.width;
	coord.height = this->cellSize_.height;
}

void gamegui::LayoutGrid::onUpdate(MyGUI::ItemBox* sender, MyGUI::Widget* item, const MyGUI::IBDrawItemInfo& info) {
	(void)sender;

	if (info.index == MyGUI::ITEM_NONE)
		return;

	if (this->mode_ == Mode::Container)
		this->fillContainerCell(item, info.index);
	else
		this->fillCustomCell(item, info.index);
}

void gamegui::LayoutGrid::onSelect(MyGUI::ItemBox* sender, size_t index) {
	(void)sender;

	if (this->mode_ != Mode::Custom || index >= this->items_.size() || !this->items_[index].isType(base::JSONType::Object))
		return;

	this->gui_.emitGridEvent(GuiEventType::GridItemClicked, this->clickHandler_, this->name_, static_cast<int>(index), this->items_[index]);
}

void gamegui::LayoutGrid::onStartDrag(MyGUI::DDContainer* sender, const MyGUI::DDItemInfo& info, bool& result) {
	(void)sender;

	int slot = 0;
	const Container* container = this->mode_ == Mode::Container ? this->resolveSlot(info.sender_index, slot) : nullptr;
	result = container && !container->slots[static_cast<size_t>(slot)].isEmpty();
}

void gamegui::LayoutGrid::onRequestDrop(MyGUI::DDContainer* sender, const MyGUI::DDItemInfo& info, bool& result) {
	(void)sender;

	const LayoutGrid* target = info.receiver ? this->gui_.findGrid(info.receiver->castType<MyGUI::ItemBox>(false)) : nullptr;
	result = target && target->mode_ == Mode::Container && info.receiver_index != MyGUI::ITEM_NONE;
}

void gamegui::LayoutGrid::onDropResult(MyGUI::DDContainer* sender, const MyGUI::DDItemInfo& info, bool success) {
	(void)sender;

	if (!success || !info.receiver || info.receiver_index == MyGUI::ITEM_NONE)
		return;

	const LayoutGrid* target = this->gui_.findGrid(info.receiver->castType<MyGUI::ItemBox>(false));
	int fromSlot = 0;
	int toSlot = 0;
	Container* from = this->resolveSlot(info.sender_index, fromSlot);
	Container* to = target ? target->resolveSlot(info.receiver_index, toSlot) : nullptr;
	if (!from || !to)
		return;

	(void)this->registry_.moveSlot(*from, *to, fromSlot, toSlot);
}

void gamegui::LayoutGrid::onCellButton(MyGUI::Widget* sender) {
	// The cell is the widget of the box the button is inside of.
	MyGUI::Widget* cell = sender;
	size_t index = MyGUI::ITEM_NONE;
	while (cell && (index = this->box_->getIndexByWidget(cell)) == MyGUI::ITEM_NONE)
		cell = cell->getParent();

	if (index == MyGUI::ITEM_NONE || index >= this->items_.size())
		return;

	const std::string button = sender->getName().starts_with(this->prefix_) ? sender->getName().substr(this->prefix_.size()) : sender->getName();
	this->gui_.emitGridEvent(GuiEventType::GridButton, this->gui_.getGridButtonHandler(button), button, static_cast<int>(index), this->items_[index]);
}

void gamegui::LayoutGrid::onScroll(MyGUI::ScrollBar* sender, size_t position) {
	(void)sender;

	this->box_->setViewOffset(MyGUI::IntPoint(0, -static_cast<int>(position)));
}
