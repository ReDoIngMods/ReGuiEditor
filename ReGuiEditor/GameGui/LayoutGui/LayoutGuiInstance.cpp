#include "LayoutGuiInstance.hpp"

#include <GameGui/Widgets/ItemIcons.hpp>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Button.h>
#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_Exception.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_ItemBox.h>
#include <MyGui/MyGUI_ImageBox.h>
#include <MyGui/MyGUI_InputManager.h>
#include <MyGui/MyGUI_LanguageManager.h>
#include <MyGui/MyGUI_LayerManager.h>
#include <MyGui/MyGUI_LayoutManager.h>
#include <MyGui/MyGUI_RenderManager.h>
#include <MyGui/MyGUI_TextBox.h>
#include <MyGui/MyGUI_Widget.h>

#include <algorithm>
#include <exception>
#include <string>
#include <utility>

constexpr float VIEW_HEIGHT = 720.0f;

gamegui::LayoutGuiInstance::LayoutGuiInstance(uint32_t id, GuiSettings settings, GuiContext context, bool destroyOnClose) :
	id_(id),
	prefix_(std::string(NAME_PREFIX) + std::to_string(id) + "_"),
	settings_(std::move(settings)),
	context_(context),
	destroyOnClose_(destroyOnClose) {

	if (this->settings_.openCloseAudio) {
		this->openEffect_ = "Gui - MenuOpen";
		this->closeEffect_ = "Gui - MenuClose";
	}

	MyGUI::Gui::getInstance().eventFrameStart += MyGUI::newDelegate(this, &LayoutGuiInstance::onFrameStart);
}

gamegui::LayoutGuiInstance::~LayoutGuiInstance() {
	if (MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr())
		gui->eventFrameStart -= MyGUI::newDelegate(this, &LayoutGuiInstance::onFrameStart);

	this->destroy();
}

std::string gamegui::LayoutGuiInstance::stripPrefix(const std::string& name) const {
	return name.starts_with(this->prefix_) ? name.substr(this->prefix_.size()) : name;
}

void gamegui::LayoutGuiInstance::emit(GuiEventType type, const std::string& handler, const std::string& widget, std::string text, double value) {
	if (!this->eventSink_ || handler.empty())
		return;

	GuiEvent event;
	event.type = type;
	event.handler = handler;
	event.widget = widget;
	event.text = std::move(text);
	event.value = value;

	this->context_.events.push(this->eventSink_, std::move(event));
}

bool gamegui::LayoutGuiInstance::load(const std::string& path) {
	const MyGUI::IntSize view = MyGUI::RenderManager::getInstance().getViewSize();

	// A layout's own roots would have no layer and MyGUI would complain; they go below a holder that gets the layer.
	this->holder_ = MyGUI::Gui::getInstance().createWidgetT("Widget", "PanelEmpty", MyGUI::IntCoord(0, 0, view.width, view.height), MyGUI::Align::Stretch, "", this->prefix_ + "Holder");
	this->holder_->setNeedMouseFocus(false);
	this->holder_->setInheritsPick(true); // The clicks that miss the layout go through to what is behind
	this->holder_->setNeedKeyFocus(false);

	MyGUI::VectorWidgetPtr widgets;
	try {
		widgets = MyGUI::LayoutManager::getInstance().loadLayout(path, this->prefix_, this->holder_);
	} catch (const std::exception& exception) {
		LOG_ERROR(CATEGORY_GUI, "Failed to load the layout '{}': {}", path, exception.what());
	}

	if (widgets.empty()) {
		this->destroy();
		return false;
	}

	for (MyGUI::Widget* widget : widgets)
		this->bindSounds(widget);

	return true;
}

// Every button of the layout clicks and highlights like the game's.
void gamegui::LayoutGuiInstance::bindSounds(MyGUI::Widget* widget) {
	if (widget->castType<MyGUI::Button>(false)) {
		widget->eventMouseButtonClick += MyGUI::newDelegate(this, &LayoutGuiInstance::onSoundClick);
		widget->eventMouseSetFocus += MyGUI::newDelegate(this, &LayoutGuiInstance::onSoundFocus);
	}

	for (size_t index = 0; index < widget->getChildCount(); ++index)
		this->bindSounds(widget->getChildAt(index));
}

void gamegui::LayoutGuiInstance::updateDim() {
	if (this->settings_.backgroundAlpha <= 0.0f)
		return;

	if (!this->dim_) {
		const MyGUI::IntSize view = MyGUI::RenderManager::getInstance().getViewSize();
		this->dim_ = MyGUI::Gui::getInstance().createWidgetT("Widget", "WhiteSkin", MyGUI::IntCoord(0, 0, view.width, view.height), MyGUI::Align::Stretch, this->settings_.getRootLayer(), "");
	}

	this->dim_->setColour(MyGUI::Colour::Black);
	this->dim_->setAlpha(this->settings_.backgroundAlpha);
	this->dim_->setNeedMouseFocus(this->settings_.isInteractive);
	this->dim_->setNeedKeyFocus(false);
}

void gamegui::LayoutGuiInstance::destroyDim() {
	if (!this->dim_)
		return;

	if (MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr())
		gui->destroyWidget(this->dim_);

	this->dim_ = nullptr;
}

void gamegui::LayoutGuiInstance::open() {
	if (this->active_ || !this->holder_)
		return;

	// The dim goes first, so that it is behind the layout.
	this->updateDim();

	MyGUI::LayerManager::getInstance().attachToLayerNode(this->settings_.getRootLayer(), this->holder_);
	this->holder_->setVisible(!this->hidden_);

	this->active_ = true;

	if (!this->openEffect_.empty())
		this->context_.effects.playSound(this->openEffect_);

	this->emit(GuiEventType::Open, this->openHandler_, {});
}

void gamegui::LayoutGuiInstance::close() {
	if (!this->active_)
		return;

	this->active_ = false;

	if (!this->closeEffect_.empty())
		this->context_.effects.playSound(this->closeEffect_);

	this->emit(GuiEventType::Close, this->closeHandler_, {});

	this->destroyDim();
	MyGUI::LayerManager::getInstance().detachFromLayer(this->holder_);

	if (this->destroyOnClose_)
		this->destroy();
}

void gamegui::LayoutGuiInstance::destroy() {
	// The effects hold sprites on the widgets, and the sliders take their delegates off them, before the widgets go.
	this->hostedEffects_.clear();
	this->sliders_.clear();
	this->grids_.clear();
	this->dropDowns_.clear();
	this->buttonHandlers_.clear();
	this->textEditHandlers_.clear();
	this->textEnterHandlers_.clear();

	this->destroyDim();
	this->active_ = false;

	if (!this->holder_)
		return;

	if (MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr())
		gui->destroyWidget(this->holder_);

	this->holder_ = nullptr;
}

void gamegui::LayoutGuiInstance::setHidden(bool hidden) {
	this->hidden_ = hidden;

	if (this->active_)
		this->holder_->setVisible(!hidden);
}

MyGUI::Widget* gamegui::LayoutGuiInstance::findWidget(const std::string& name) const {
	return this->holder_ ? this->holder_->findWidget(this->prefix_ + name) : nullptr;
}

bool gamegui::LayoutGuiInstance::setText(const std::string& name, const std::string& text) {
	MyGUI::Widget* widget = this->findWidget(name);
	if (!widget)
		return false;

	// The text may hold localisation tags, as the texts of a layout do.
	const MyGUI::UString translated = MyGUI::LanguageManager::getInstance().replaceTags(text);

	if (MyGUI::TextBox* textBox = widget->castType<MyGUI::TextBox>(false)) {
		textBox->setCaption(translated);
		return true;
	}

	if (MyGUI::EditBox* editBox = widget->castType<MyGUI::EditBox>(false)) {
		editBox->setCaption(translated);
		return true;
	}

	return false;
}

bool gamegui::LayoutGuiInstance::setVisible(const std::string& name, bool visible) {
	MyGUI::Widget* widget = this->findWidget(name);
	if (!widget)
		return false;

	widget->setVisible(visible);
	return true;
}

bool gamegui::LayoutGuiInstance::setButtonCallback(const std::string& name, std::string handler) {
	MyGUI::Widget* widget = this->findWidget(name);
	if (!widget)
		return false;

	// Setting a callback again replaces the first, so the widget is bound once.
	if (!this->buttonHandlers_.contains(widget))
		widget->eventMouseButtonClick += MyGUI::newDelegate(this, &LayoutGuiInstance::onClick);

	this->buttonHandlers_[widget] = std::move(handler);
	return true;
}

bool gamegui::LayoutGuiInstance::setButtonState(const std::string& name, bool selected) {
	MyGUI::Widget* widget = this->findWidget(name);
	MyGUI::Button* button = widget ? widget->castType<MyGUI::Button>(false) : nullptr;
	if (!button)
		return false;

	button->setStateSelected(selected);
	return true;
}

bool gamegui::LayoutGuiInstance::setWidgetState(const std::string& name, const std::string& state) {
	MyGUI::Widget* widget = this->findWidget(name);
	if (!widget)
		return false;

	widget->_setWidgetState(state);
	return true;
}

bool gamegui::LayoutGuiInstance::setImage(const std::string& name, const std::string& image) {
	MyGUI::Widget* widget = this->findWidget(name);
	MyGUI::ImageBox* box = widget ? widget->castType<MyGUI::ImageBox>(false) : nullptr;
	if (!box)
		return false;

	box->setImageTexture(image);
	return true;
}

bool gamegui::LayoutGuiInstance::setIconImage(const std::string& name, const base::Uuid& item) {
	MyGUI::Widget* widget = this->findWidget(name);
	MyGUI::ImageBox* box = widget ? widget->castType<MyGUI::ImageBox>(false) : nullptr;
	if (!box)
		return false;

	ItemIcons::show(box, item);
	return true;
}

bool gamegui::LayoutGuiInstance::setColour(const std::string& name, const MyGUI::Colour& colour) {
	MyGUI::Widget* widget = this->findWidget(name);
	if (!widget)
		return false;

	widget->setColour(colour);
	return true;
}

bool gamegui::LayoutGuiInstance::setTextEditCallback(const std::string& name, std::string handler) {
	MyGUI::Widget* widget = this->findWidget(name);
	MyGUI::EditBox* box = widget ? widget->castType<MyGUI::EditBox>(false) : nullptr;
	if (!box)
		return false;

	if (!this->textEditHandlers_.contains(widget))
		box->eventEditTextChange += MyGUI::newDelegate(this, &LayoutGuiInstance::onEditTextChange);

	this->textEditHandlers_[widget] = std::move(handler);
	return true;
}

bool gamegui::LayoutGuiInstance::setTextEnterCallback(const std::string& name, std::string handler) {
	MyGUI::Widget* widget = this->findWidget(name);
	MyGUI::EditBox* box = widget ? widget->castType<MyGUI::EditBox>(false) : nullptr;
	if (!box)
		return false;

	if (!this->textEnterHandlers_.contains(widget))
		box->eventEditSelectAccept += MyGUI::newDelegate(this, &LayoutGuiInstance::onEditSelectAccept);

	this->textEnterHandlers_[widget] = std::move(handler);
	return true;
}

bool gamegui::LayoutGuiInstance::setFocus(const std::string& name) {
	MyGUI::Widget* widget = this->findWidget(name);
	if (!widget)
		return false;

	MyGUI::InputManager::getInstance().setKeyFocusWidget(widget);
	return true;
}

bool gamegui::LayoutGuiInstance::getAbsolutePosition(const std::string& name, int& x, int& y) const {
	const MyGUI::Widget* widget = this->findWidget(name);
	const uint32_t height = this->context_.canvasHeight;
	if (!widget || height == 0)
		return false;

	const MyGUI::IntPoint position = widget->getAbsolutePosition();
	x = static_cast<int>(static_cast<float>(position.left) * VIEW_HEIGHT / static_cast<float>(height));
	y = static_cast<int>(static_cast<float>(position.top) * VIEW_HEIGHT / static_cast<float>(height));
	return true;
}

gamegui::LayoutSlider* gamegui::LayoutGuiInstance::findSlider(const std::string& name) {
	const auto found = this->sliders_.find(name);
	if (found != this->sliders_.end())
		return found->second.slider.get();

	MyGUI::Widget* host = this->findWidget(name);
	if (!host)
		return nullptr;

	auto slider = std::make_unique<LayoutSlider>(host, this->prefix_);
	if (!slider->isValid())
		return nullptr;

	LayoutSlider* result = slider.get();
	SliderEntry& entry = this->sliders_[name];
	entry.slider = std::move(slider);

	result->setOnChanged([this, name](int position) -> void {
		this->emit(GuiEventType::SliderChanged, this->sliders_[name].handler, name, {}, position);
	});

	return result;
}

bool gamegui::LayoutGuiInstance::createHorizontalSlider(const std::string& name, int range, int position, std::string handler) {
	MyGUI::Widget* host = this->findWidget(name);
	if (!host)
		return false;

	this->sliders_.erase(name);

	// A host that the layout left empty gets the game's slider.
	std::string prefix = this->prefix_;
	if (!host->findWidget(prefix + "Handle")) {
		prefix += "Slider" + std::to_string(this->nextSliderTemplate_++) + "_";

		try {
			(void)MyGUI::LayoutManager::getInstance().loadLayout(SLIDER_TEMPLATE, prefix, host);
		} catch (const std::exception& exception) {
			LOG_ERROR(CATEGORY_GUI, "Failed to load the layout of a slider: {}", exception.what());
			return false;
		}
	}

	auto slider = std::make_unique<LayoutSlider>(host, prefix);
	if (!slider->isValid())
		return false;

	slider->setOnChanged([this, name](int value) -> void {
		this->emit(GuiEventType::SliderChanged, this->sliders_[name].handler, name, {}, value);
	});
	slider->setData(range, position);

	SliderEntry& entry = this->sliders_[name];
	entry.slider = std::move(slider);
	entry.handler = std::move(handler);
	return true;
}

bool gamegui::LayoutGuiInstance::setSliderData(const std::string& name, int range, int position) {
	LayoutSlider* slider = this->findSlider(name);
	if (!slider)
		return false;

	slider->setData(range, position);
	return true;
}

bool gamegui::LayoutGuiInstance::setSliderPosition(const std::string& name, int position) {
	LayoutSlider* slider = this->findSlider(name);
	if (!slider)
		return false;

	slider->setPosition(position);
	return true;
}

bool gamegui::LayoutGuiInstance::setSliderRangeLimit(const std::string& name, int limit) {
	LayoutSlider* slider = this->findSlider(name);
	if (!slider)
		return false;

	slider->setRangeLimit(limit);
	return true;
}

bool gamegui::LayoutGuiInstance::setSliderCallback(const std::string& name, std::string handler) {
	if (!this->findSlider(name))
		return false;

	this->sliders_[name].handler = std::move(handler);
	return true;
}

gamegui::LayoutGrid* gamegui::LayoutGuiInstance::findGrid(const std::string& name) {
	const auto found = this->grids_.find(name);
	if (found != this->grids_.end())
		return found->second.get();

	MyGUI::Widget* widget = this->findWidget(name);
	MyGUI::ItemBox* box = widget ? widget->castType<MyGUI::ItemBox>(false) : nullptr;
	if (!box)
		return nullptr;

	auto grid = std::make_unique<LayoutGrid>(*this, box, this->context_.containers, name, this->prefix_ + "Grid" + name + "_");
	grid->bindContainers(this->getContainersOf(name));

	return (this->grids_[name] = std::move(grid)).get();
}

const gamegui::LayoutGrid* gamegui::LayoutGuiInstance::findGrid(const MyGUI::ItemBox* box) const {
	for (const auto& [name, grid] : this->grids_) {
		if (grid->getBox() == box)
			return grid.get();
	}

	return nullptr;
}

std::string gamegui::LayoutGuiInstance::getGridButtonHandler(const std::string& button) const {
	const auto found = this->gridButtonHandlers_.find(button);
	return found == this->gridButtonHandlers_.end() ? std::string() : found->second;
}

int gamegui::LayoutGuiInstance::toPixels(float units) const {
	return static_cast<int>(units * static_cast<float>(this->context_.canvasHeight) / VIEW_HEIGHT);
}

void gamegui::LayoutGuiInstance::emitGridEvent(GuiEventType type, const std::string& handler, const std::string& widget, int index, const base::JSONValue& data) {
	if (!this->eventSink_ || handler.empty())
		return;

	GuiEvent event;
	event.type = type;
	event.handler = handler;
	event.widget = widget;
	event.slot = index;
	event.data = data;

	this->context_.events.push(this->eventSink_, std::move(event));
}

std::vector<int> gamegui::LayoutGuiInstance::getContainersOf(const std::string& gridName) const {
	std::vector<int> ids;
	for (const std::string& key : { gridName, std::string() }) {
		const auto found = this->containerIds_.find(key);
		if (found == this->containerIds_.end())
			continue;

		// A container that is in both lists counts once.
		for (const int id : found->second) {
			if (std::find(ids.begin(), ids.end(), id) == ids.end())
				ids.push_back(id);
		}
	}

	return ids;
}

bool gamegui::LayoutGuiInstance::setContainers(const std::string& name, const std::vector<int>& containerIds) {
	if (!name.empty() && !this->findGrid(name))
		return false;

	this->containerIds_[name] = containerIds;

	for (const auto& [gridName, grid] : this->grids_)
		grid->bindContainers(this->getContainersOf(gridName));

	return true;
}

bool gamegui::LayoutGuiInstance::createGrid(const std::string& name, const std::string& layout, int itemWidth, int itemHeight, int itemCount) {
	LayoutGrid* grid = this->findGrid(name);
	if (!grid)
		return false;

	grid->makeCustom(layout, itemWidth, itemHeight, itemCount);
	return true;
}

bool gamegui::LayoutGuiInstance::setGridItem(const std::string& name, int index, base::JSONValue data) {
	LayoutGrid* grid = this->findGrid(name);
	if (!grid)
		return false;

	grid->setItem(index, std::move(data));
	return true;
}

bool gamegui::LayoutGuiInstance::clearGrid(const std::string& name) {
	LayoutGrid* grid = this->findGrid(name);
	if (!grid)
		return false;

	grid->clear();
	return true;
}

// The file is a list of items, as the game's recipe files are; each is an item of the grid as it is.
bool gamegui::LayoutGuiInstance::addGridItemsFromFile(const std::string& name, const std::string& path) {
	LayoutGrid* grid = this->findGrid(name);
	if (!grid)
		return false;

	base::JSONValue list;
	if (!this->context_.fileSystem.readJsonFile(path, list) || !list.isType(base::JSONType::Array)) {
		LOG_ERROR(CATEGORY_GUI, "GuiInterface: '{}' is not a list of grid items.", path);
		return false;
	}

	const base::JSONArray& array = list.as<base::JSONArray>();
	for (size_t index = 0; index < array.size(); ++index)
		grid->setItem(static_cast<int>(index), array[index]);

	return true;
}

bool gamegui::LayoutGuiInstance::setGridItemClickedCallback(const std::string& name, std::string handler) {
	LayoutGrid* grid = this->findGrid(name);
	if (!grid)
		return false;

	grid->setClickHandler(std::move(handler));
	return true;
}

bool gamegui::LayoutGuiInstance::setItemIcon(const std::string& name, const std::string& resource, const std::string& group, const std::string& item) {
	MyGUI::Widget* widget = this->findWidget(name);
	MyGUI::ImageBox* box = widget ? widget->castType<MyGUI::ImageBox>(false) : nullptr;
	if (!box)
		return false;

	box->setItemResource(resource);
	box->setItemGroup(group);
	box->setItemName(item);
	return true;
}

bool gamegui::LayoutGuiInstance::createDropDown(const std::string& name, std::string handler, std::vector<std::string> options) {
	MyGUI::Widget* host = this->findWidget(name);
	if (!host)
		return false;

	if (this->dropDowns_.contains(name)) {
		LOG_WARNING(CATEGORY_GUI, "GuiInterface:createDropDown: '{}' already has a drop down.", name);
		return true;
	}

	this->dropDowns_[name] = std::make_unique<LayoutDropDown>(*this, host, name, this->prefix_ + "DropDown" + name + "_", std::move(handler), std::move(options));
	return true;
}

bool gamegui::LayoutGuiInstance::setSelectedDropDownItem(const std::string& name, const std::string& option) {
	const auto found = this->dropDowns_.find(name);
	if (found == this->dropDowns_.end()) {
		LOG_WARNING(CATEGORY_GUI, "GuiInterface:setSelectedDropDownItem: '{}' has no drop down.", name);
		return true;
	}

	found->second->select(option);
	return true;
}

void gamegui::LayoutGuiInstance::emitDropDownChanged(const std::string& handler, const std::string& name, const std::string& option) {
	this->emit(GuiEventType::DropDownChanged, handler, name, option);
}

void gamegui::LayoutGuiInstance::host(const std::string& key, MyGUI::Widget* widget, const std::string& effect, bool isLooping) {
	HostedEffect hosted{ std::make_unique<effects::EffectInstance>(this->context_.effects, widget, effect), isLooping };

	// An effect started again on the same widget replaces the first.
	this->hostedEffects_.erase(key);

	if (hosted.instance->start())
		this->hostedEffects_[key] = std::move(hosted);
}

bool gamegui::LayoutGuiInstance::playEffect(const std::string& name, const std::string& effect, bool isLooping) {
	MyGUI::Widget* widget = this->findWidget(name);
	if (!widget)
		return false;

	this->host(name, widget, effect, isLooping);
	return true;
}

bool gamegui::LayoutGuiInstance::playGridEffect(const std::string& gridName, int index, const std::string& effect, bool isLooping) {
	LayoutGrid* grid = this->findGrid(gridName);
	if (!grid)
		return false;

	// An item that is scrolled out of sight has no widget, and nothing to play on.
	if (index >= 0) {
		if (MyGUI::Widget* item = grid->getBox()->getWidgetByIndex(static_cast<size_t>(index)))
			this->host(gridName + "#" + std::to_string(index), item, effect, isLooping);
	}

	return true;
}

void gamegui::LayoutGuiInstance::stopEffect(const std::string& name) {
	const std::string gridPrefix = name + "#";
	for (auto iterator = this->hostedEffects_.begin(); iterator != this->hostedEffects_.end();) {
		if (iterator->first == name || iterator->first.starts_with(gridPrefix))
			iterator = this->hostedEffects_.erase(iterator);
		else
			++iterator;
	}
}

void gamegui::LayoutGuiInstance::setOpenCloseEffect(std::string openEffect, std::string closeEffect) {
	this->openEffect_ = std::move(openEffect);
	this->closeEffect_ = std::move(closeEffect);
}

void gamegui::LayoutGuiInstance::onFrameStart(float deltaTime) {
	for (const auto& [name, grid] : this->grids_)
		grid->frame();

	for (auto iterator = this->hostedEffects_.begin(); iterator != this->hostedEffects_.end();) {
		effects::EffectInstance& instance = *iterator->second.instance;
		instance.update(deltaTime);

		const bool isDone = !instance.isPlaying() && !(iterator->second.isLooping && instance.start());
		if (isDone)
			iterator = this->hostedEffects_.erase(iterator);
		else
			++iterator;
	}
}

void gamegui::LayoutGuiInstance::onSoundClick(MyGUI::Widget*) {
	this->context_.effects.playSound("Gui - Click");
}

void gamegui::LayoutGuiInstance::onSoundFocus(MyGUI::Widget*, MyGUI::Widget*) {
	this->context_.effects.playSound("Gui - Highlight");
}

void gamegui::LayoutGuiInstance::onClick(MyGUI::Widget* sender) {
	const auto found = this->buttonHandlers_.find(sender);
	if (found != this->buttonHandlers_.end())
		this->emit(GuiEventType::Click, found->second, this->stripPrefix(sender->getName()));
}

void gamegui::LayoutGuiInstance::onEditTextChange(MyGUI::EditBox* sender) {
	const auto found = this->textEditHandlers_.find(sender);
	if (found != this->textEditHandlers_.end())
		this->emit(GuiEventType::TextEdit, found->second, this->stripPrefix(sender->getName()), sender->getOnlyText().asUTF8());
}

void gamegui::LayoutGuiInstance::onEditSelectAccept(MyGUI::EditBox* sender) {
	const auto found = this->textEnterHandlers_.find(sender);
	if (found != this->textEnterHandlers_.end())
		this->emit(GuiEventType::TextEnter, found->second, this->stripPrefix(sender->getName()), sender->getOnlyText().asUTF8());
}
