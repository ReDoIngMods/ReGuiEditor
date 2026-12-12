#include "ContainerBoxBehavior.hpp"

#include "../JsonGuiInstance.hpp"
#include "../JsonGuiParsing.hpp"

#include <GameGui/Widgets/ItemIcons.hpp>

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONValue.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_ImageBox.h>
#include <MyGui/MyGUI_InputManager.h>
#include <MyGui/MyGUI_LayerManager.h>
#include <MyGui/MyGUI_TextBox.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>


constexpr std::string_view CONTAINER_ID_KEY = "ReGui.ContainerId";
constexpr std::string_view SLOT_KEY = "ReGui.Slot";

constexpr int SLOT_GAP = 2;
constexpr int SLOT_PADDING = 4;

bool gamegui::ContainerBoxBehavior::consumes(std::string_view key) const {
	return key == "ContainerData";
}

gamegui::Container* gamegui::ContainerBoxBehavior::getContainer() const {
	return this->gui_.getContainers().find(this->containerId_);
}

int gamegui::ContainerBoxBehavior::getTotalRows() const {
	const Container* container = this->getContainer();
	if (!container || this->columns_ < 1)
		return this->rows_;

	return std::max((container->getSize() + this->columns_ - 1) / this->columns_, 1);
}

int gamegui::ContainerBoxBehavior::getVisibleSlotIndex(const MyGUI::Widget* background) const {
	for (size_t index = 0; index < this->slots_.size(); ++index) {
		if (this->slots_[index].background == background)
			return static_cast<int>(index);
	}

	return -1;
}

void gamegui::ContainerBoxBehavior::update(const base::JSONValue& node, bool force) {
	(void)force;

	const base::JSONValue& data = gamegui::JsonGui::getValue(node, "ContainerData");

	const auto units = [&](const base::JSONValue& source, const char* key) -> int {
		return this->gui_.toPixels(static_cast<float>(gamegui::JsonGui::getValue(source, key).getOr(0.0)));
	};

	this->containerId_ = gamegui::JsonGui::getValue(data, "ContainerId").getOr(-1);

	this->dropIds_.clear();
	if (const base::JSONValue& ids = gamegui::JsonGui::getValue(data, "DropContainerIds"); ids.isType(base::JSONType::Array)) {
		for (const base::JSONValue& id : ids.as<base::JSONArray>())
			this->dropIds_.push_back(id.getOr(-1));
	}

	const base::JSONValue& itemSize = gamegui::JsonGui::getValue(data, "ItemSize");
	const MyGUI::IntSize size(std::max(units(itemSize, "width"), 1), std::max(units(itemSize, "height"), 1));
	const MyGUI::IntPoint offset(units(data, "ContainerOffsetX"), units(data, "ContainerOffsetY"));

	// The width and height of the data are the room for the grid, not a count of slots.
	const int columns = std::max(units(data, "ContainerWidth") / size.width, 1);
	const int rows = std::max(units(data, "ContainerHeight") / size.height, 1);

	const bool hasSlider = gamegui::JsonGui::getBool(data, "AddScrollSlider");
	const MyGUI::IntCoord sliderCoord(units(data, "SliderOffsetX"), units(data, "SliderOffsetY"), units(data, "SliderWidth"), units(data, "SliderHeight"));

	this->endDragHandler_ = gamegui::JsonGui::getString(data, "ItemEndDragCallback");
	this->automaticTransactions_ = gamegui::JsonGui::getBool(data, "AutomaticTransactions", true);

	const bool gridChanged = size != this->itemSize_ || offset != this->offset_ || columns != this->columns_ || rows != this->rows_ || this->slots_.empty();
	const bool sliderChanged = hasSlider != this->hasSlider_ || sliderCoord != this->sliderCoord_ || (hasSlider && !this->sliderTrack_);

	this->itemSize_ = size;
	this->offset_ = offset;
	this->columns_ = columns;
	this->rows_ = rows;
	this->hasSlider_ = hasSlider;
	this->sliderCoord_ = sliderCoord;

	if (gridChanged)
		this->rebuildSlots();

	if (gridChanged || sliderChanged)
		this->rebuildSlider();

	this->hasShown_ = false;
	this->refresh();
}

void gamegui::ContainerBoxBehavior::rebuildSlots() {
	this->clearGhost();

	for (const Slot& slot : this->slots_)
		MyGUI::Gui::getInstance().destroyWidget(slot.background);

	this->slots_.clear();

	const int count = this->columns_ * this->rows_;
	this->slots_.reserve(static_cast<size_t>(count));

	for (int index = 0; index < count; ++index) {
		const int column = index % this->columns_;
		const int row = index / this->columns_;

		Slot slot;
		slot.background = this->widget_->createWidgetT("Widget", "WhiteSkin",
			MyGUI::IntCoord(this->offset_.left + column * this->itemSize_.width, this->offset_.top + row * this->itemSize_.height, this->itemSize_.width - SLOT_GAP, this->itemSize_.height - SLOT_GAP),
			MyGUI::Align::Default);
		slot.background->setColour(MyGUI::Colour(0.16f, 0.17f, 0.18f));
		slot.background->setAlpha(0.9f);

		MyGUI::Widget* icon = slot.background->createWidgetT("ImageBox", "ImageBox",
			MyGUI::IntCoord(SLOT_PADDING, SLOT_PADDING, this->itemSize_.width - SLOT_GAP - 2 * SLOT_PADDING, this->itemSize_.height - SLOT_GAP - 2 * SLOT_PADDING),
			MyGUI::Align::Stretch);
		icon->setNeedMouseFocus(false);
		slot.icon = icon->castType<MyGUI::ImageBox>();

		slot.quantity = slot.background->createWidgetT("TextBox", "TextBox",
			MyGUI::IntCoord(0, 0, this->itemSize_.width - SLOT_GAP - SLOT_PADDING, this->itemSize_.height - SLOT_GAP),
			MyGUI::Align::Stretch);
		slot.quantity->setNeedMouseFocus(false);
		slot.quantity->setProperty("TextAlign", "Right Bottom");

		slot.background->eventMouseButtonPressed += MyGUI::newDelegate(this, &ContainerBoxBehavior::onSlotPressed);
		slot.background->eventMouseDrag += MyGUI::newDelegate(this, &ContainerBoxBehavior::onSlotDrag);
		slot.background->eventMouseButtonReleased += MyGUI::newDelegate(this, &ContainerBoxBehavior::onSlotReleased);
		slot.background->eventMouseButtonClick += MyGUI::newDelegate(this, &ContainerBoxBehavior::onSlotClick);
		slot.background->eventMouseWheel += MyGUI::newDelegate(this, &ContainerBoxBehavior::onWheel);

		this->slots_.push_back(slot);
	}

	this->widget_->eventMouseWheel += MyGUI::newDelegate(this, &ContainerBoxBehavior::onWheel);
}

void gamegui::ContainerBoxBehavior::rebuildSlider() {
	if (this->sliderTrack_) {
		MyGUI::Gui::getInstance().destroyWidget(this->sliderTrack_);
		this->sliderTrack_ = nullptr;
		this->sliderHandle_ = nullptr;
	}

	if (!this->hasSlider_)
		return;

	this->sliderTrack_ = this->widget_->createWidgetT("Widget", "WhiteSkin", this->sliderCoord_, MyGUI::Align::Default);
	this->sliderTrack_->setColour(MyGUI::Colour(0.16f, 0.17f, 0.18f));
	this->sliderTrack_->eventMouseButtonPressed += MyGUI::newDelegate(this, &ContainerBoxBehavior::onSliderDrag);
	this->sliderTrack_->eventMouseDrag += MyGUI::newDelegate(this, &ContainerBoxBehavior::onSliderDrag);

	this->sliderHandle_ = this->sliderTrack_->createWidgetT("Widget", "WhiteSkin", MyGUI::IntCoord(0, 0, this->sliderCoord_.width, this->sliderCoord_.width), MyGUI::Align::Default);
	this->sliderHandle_->setColour(MyGUI::Colour(0.6f, 0.62f, 0.65f));
	this->sliderHandle_->setNeedMouseFocus(false);
}

void gamegui::ContainerBoxBehavior::layoutSlider() {
	if (!this->sliderTrack_)
		return;

	const int total = this->getTotalRows();
	const bool scrolls = total > this->rows_;
	this->sliderTrack_->setVisible(scrolls);
	if (!scrolls)
		return;

	const int trackHeight = this->sliderCoord_.height;
	const int handleHeight = std::max(trackHeight * this->rows_ / total, std::min(trackHeight, this->sliderCoord_.width * 2));
	const int travel = trackHeight - handleHeight;
	const int hiddenRows = total - this->rows_;

	this->sliderHandle_->setCoord(0, hiddenRows > 0 ? travel * this->firstRow_ / hiddenRows : 0, this->sliderCoord_.width, handleHeight);
}

void gamegui::ContainerBoxBehavior::scrollTo(int row) {
	const int hiddenRows = std::max(this->getTotalRows() - this->rows_, 0);
	const int clamped = std::clamp(row, 0, hiddenRows);
	if (clamped == this->firstRow_)
		return;

	this->firstRow_ = clamped;
	this->hasShown_ = false;
}

void gamegui::ContainerBoxBehavior::refresh() {
	const Container* container = this->getContainer();

	State state;
	state.containerId = this->containerId_;
	state.found = container != nullptr;
	state.revision = container ? container->revision : 0;
	state.size = container ? container->getSize() : -1;
	state.firstRow = this->firstRow_;

	if (this->hasShown_ && state == this->shown_)
		return;

	this->hasShown_ = true;
	this->shown_ = state;

	// The container may have shrunk below the rows that are scrolled past.
	this->firstRow_ = std::clamp(this->firstRow_, 0, std::max(this->getTotalRows() - this->rows_, 0));

	for (size_t index = 0; index < this->slots_.size(); ++index) {
		Slot& slot = this->slots_[index];
		const int containerSlot = (this->firstRow_ + static_cast<int>(index) / this->columns_) * this->columns_ + static_cast<int>(index) % this->columns_;

		const bool exists = container && containerSlot < container->getSize();
		slot.background->setVisible(true);
		slot.background->setAlpha(exists ? 0.9f : 0.35f);

		slot.background->setUserString(std::string(CONTAINER_ID_KEY), std::to_string(this->containerId_));
		slot.background->setUserString(std::string(SLOT_KEY), exists ? std::to_string(containerSlot) : std::string("-1"));

		const ContainerItem* item = exists ? &container->slots[static_cast<size_t>(containerSlot)] : nullptr;
		if (!item || item->isEmpty()) {
			slot.icon->setVisible(false);
			slot.quantity->setVisible(false);
			continue;
		}

		ItemIcons::show(slot.icon, item->uuid);

		slot.quantity->setVisible(item->quantity > 1);
		slot.quantity->setProperty("Caption", std::to_string(item->quantity));
	}

	this->layoutSlider();
}

void gamegui::ContainerBoxBehavior::frame(float deltaTime) {
	(void)deltaTime;
	this->refresh();
}

void gamegui::ContainerBoxBehavior::onWheel(MyGUI::Widget* sender, int rel) {
	(void)sender;

	// The wheel turns down the list: a negative step moves the rows up.
	this->scrollTo(this->firstRow_ + (rel > 0 ? -1 : 1));
}

void gamegui::ContainerBoxBehavior::onSliderDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;
	(void)left;

	if (id != MyGUI::MouseButton::Left || !this->sliderTrack_)
		return;

	const int hiddenRows = std::max(this->getTotalRows() - this->rows_, 0);
	const int trackHeight = std::max(this->sliderCoord_.height, 1);
	const double fraction = static_cast<double>(top - this->sliderTrack_->getAbsoluteTop()) / trackHeight;
	this->scrollTo(static_cast<int>(std::lround(fraction * hiddenRows)));
}

void gamegui::ContainerBoxBehavior::clearGhost() {
	if (this->ghost_) {
		MyGUI::Gui::getInstance().destroyWidget(this->ghost_);
		this->ghost_ = nullptr;
	}

	this->dragSlot_ = -1;
}

void gamegui::ContainerBoxBehavior::onSlotPressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)left;
	(void)top;

	if (id != MyGUI::MouseButton::Left)
		return;

	const Container* container = this->getContainer();
	const int slot = std::atoi(sender->getUserString(std::string(SLOT_KEY)).c_str());
	if (container && slot >= 0 && slot < container->getSize() && !container->slots[static_cast<size_t>(slot)].isEmpty())
		this->dragSlot_ = slot;
}

void gamegui::ContainerBoxBehavior::onSlotDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;

	if (id != MyGUI::MouseButton::Left || this->dragSlot_ < 0)
		return;

	const Container* container = this->getContainer();
	if (!container || this->dragSlot_ >= container->getSize())
		return;

	if (!this->ghost_) {
		this->ghost_ = MyGUI::Gui::getInstance().createWidgetT("ImageBox", "ImageBox", MyGUI::IntCoord(0, 0, this->itemSize_.width, this->itemSize_.height), MyGUI::Align::Default, "DragAndDrop", "");
		this->ghost_->setNeedMouseFocus(false);
		this->ghost_->setNeedKeyFocus(false);
		ItemIcons::show(this->ghost_->castType<MyGUI::ImageBox>(), container->slots[static_cast<size_t>(this->dragSlot_)].uuid);
	}

	this->ghost_->setPosition(left - this->itemSize_.width / 2, top - this->itemSize_.height / 2);
}

void gamegui::ContainerBoxBehavior::onSlotReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;

	if (id != MyGUI::MouseButton::Left || this->dragSlot_ < 0)
		return;

	const int slot = this->dragSlot_;
	const bool wasDragged = this->ghost_ != nullptr;

	// The pressed slot keeps the mouse until the release is over, so the slot under the mouse comes from the layers.
	MyGUI::Widget* target = MyGUI::LayerManager::getInstance().getWidgetFromPoint(left, top);

	this->clearGhost();

	// A press and a release on the same slot is a click, which the click handler takes.
	if (!wasDragged)
		return;

	ContainerRegistry& registry = this->gui_.getContainers();
	Container* source = this->getContainer();

	if (source && target) {
		const std::string targetId = target->getUserString(std::string(CONTAINER_ID_KEY));
		const int targetSlot = std::atoi(target->getUserString(std::string(SLOT_KEY)).c_str());
		Container* destination = targetId.empty() ? nullptr : registry.find(std::atoi(targetId.c_str()));

		if (destination && targetSlot >= 0 && this->automaticTransactions_) {
			(void)registry.beginTransaction();
			(void)registry.moveSlot(*source, *destination, slot, targetSlot);
			(void)registry.endTransaction();
		}
	}

	// The script learns that an item left the box, wherever it went.
	GuiEvent event;
	event.type = GuiEventType::ItemEndDrag;
	event.handler = this->endDragHandler_;
	event.widget = this->widget_->getName();
	event.containerId = this->containerId_;
	event.slot = slot;
	this->gui_.emitEvent(std::move(event));
}

void gamegui::ContainerBoxBehavior::onSlotClick(MyGUI::Widget* sender) {
	if (!MyGUI::InputManager::getInstance().isShiftPressed())
		return;

	ContainerRegistry& registry = this->gui_.getContainers();
	Container* source = this->getContainer();
	const int slot = std::atoi(sender->getUserString(std::string(SLOT_KEY)).c_str());
	if (!source || slot < 0)
		return;

	// To the first of the drop containers that takes the item.
	for (const int id : this->dropIds_) {
		Container* destination = registry.find(id);
		if (!destination || destination == source)
			continue;

		(void)registry.beginTransaction();
		const bool moved = registry.moveToAny(*source, slot, *destination);
		(void)registry.endTransaction();

		if (moved)
			return;
	}
}
