#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "JsonGuiInstance.hpp"

#include <GameGui/Containers/ContainerRegistry.hpp>
#include <Effects/EffectSystem.hpp>
#include <Platform/FileSystem/FileSystem.hpp>

#include "JsonGuiLayout.hpp"
#include "JsonGuiOverlay.hpp"
#include "Behaviors/PreviewBoxBehavior.hpp"
#include "JsonGuiParsing.hpp"

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONObject.hpp>
#include <Base/Json/JSONValue.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_ImageBox.h>
#include <MyGui/MyGUI_RenderManager.h>
#include <MyGui/MyGUI_ResourceManager.h>
#include <MyGui/MyGUI_SkinManager.h>
#include <MyGui/MyGUI_TextBox.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>
#include <MyGui/MyGUI_WidgetManager.h>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>


constexpr float VIEW_HEIGHT = 720.0f;
constexpr int DEFAULT_SIZE = 100;
constexpr std::string_view DEFAULT_POPUP_LAYER = "DragAndDrop";

// The hotbar the engine puts into a gui. The game does not say where; this is the bottom middle of the root.
constexpr int HOTBAR_SLOT_SIZE = 74;
constexpr int HOTBAR_MARGIN = 8;

gamegui::JsonGuiInstance::JsonGuiInstance(uint32_t id, GuiSettings settings, GuiContext context) : id_(id), settings_(std::move(settings)), context_(context) {
	MyGUI::Gui::getInstance().eventFrameStart += MyGUI::newDelegate(this, &JsonGuiInstance::onFrameStart);
}

gamegui::JsonGuiInstance::~JsonGuiInstance() {
	if (MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr())
		gui->eventFrameStart -= MyGUI::newDelegate(this, &JsonGuiInstance::onFrameStart);

	this->destroyAll();
}

int gamegui::JsonGuiInstance::toPixels(float units) const {
	return static_cast<int>(units * static_cast<float>(this->context_.canvasHeight) / VIEW_HEIGHT);
}

int gamegui::JsonGuiInstance::toViewUnits(int pixels) const {
	const uint32_t height = this->context_.canvasHeight;
	return height == 0 ? 0 : static_cast<int>(static_cast<float>(pixels) * VIEW_HEIGHT / static_cast<float>(height));
}

void gamegui::JsonGuiInstance::emitEvent(GuiEvent event) {
	if (!this->eventSink_ || event.handler.empty())
		return;

	this->context_.events.push(this->eventSink_, std::move(event));
}

MyGUI::Widget* gamegui::JsonGuiInstance::createWidget(MyGUI::Widget* parent, const std::string& layer, const std::string& type, const std::string& skin, const MyGUI::IntCoord& coord, const std::string& name) const {
	if (!MyGUI::WidgetManager::getInstance().isFactoryExist(type)) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: Error parsing widget, Widget has invalid Type. : '{}' ({})", name, type);
		return nullptr;
	}

	if (!skin.empty() && !MyGUI::SkinManager::getInstance().isExist(skin) && !MyGUI::ResourceManager::getInstance().isExist(skin)) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: Error parsing widget, Widget has invalid Skin. : '{}' ({})", name, skin);
		return nullptr;
	}

	try {
		if (parent)
			return parent->createWidgetT(type, skin, coord, MyGUI::Align::Default, name);

		return MyGUI::Gui::getInstance().createWidgetT(type, skin, coord, MyGUI::Align::Default, layer, name);
	} catch (const std::exception& exception) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: Error parsing widget : '{}' ({}): {}", name, type, exception.what());
		return nullptr;
	}
}

const base::JSONValue* gamegui::JsonGuiInstance::expandSubLayout(const base::JSONValue& node) {
	const std::string path = gamegui::JsonGui::getString(node, "SubLayoutPath");
	if (path.empty()) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: SubLayout '{}' has no 'SubLayoutPath'.", gamegui::JsonGui::getString(node, "Name"));
		return nullptr;
	}

	base::JSONValue loaded;
	if (!this->context_.fileSystem.readJsonFile(path, loaded) || !loaded.isType(base::JSONType::Object)) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: failed to read or parse SubLayout '{}'.", path);
		return nullptr;
	}

	// The root of the file takes the place of the node, at the node's position.
	base::JSONObject replacement = loaded.as<base::JSONObject>();
	for (const char* key : { "x", "y" }) {
		const base::JSONValue& value = gamegui::JsonGui::getValue(node, key);
		replacement[key] = value.isType(base::JSONType::None) ? base::JSONValue(0) : value;
	}

	this->expansions_.emplace_back(std::move(replacement));
	return &this->expansions_.back();
}

const base::JSONValue* gamegui::JsonGuiInstance::expandHotbar(const base::JSONValue& node) {
	const base::JSONValue& hotbar = gamegui::JsonGui::getValue(node, "Hotbar");
	// A Lua table without keys comes out as an empty array; it asks for the hotbar as well.
	const bool isEmptyTable = hotbar.isType(base::JSONType::Array) && hotbar.as<base::JSONArray>().empty();
	if (!hotbar.isType(base::JSONType::Object) && !isEmptyTable)
		return &node;

	const int slots = ContainerRegistry::HOTBAR_SIZE;
	const double rootWidth = gamegui::JsonGui::getValue(node, "width").getOr(static_cast<double>(DEFAULT_SIZE));
	const double rootHeight = gamegui::JsonGui::getValue(node, "height").getOr(static_cast<double>(DEFAULT_SIZE));
	const int width = slots * HOTBAR_SLOT_SIZE;

	base::JSONObject data;
	data.insert("ContainerId", this->context_.containers.getHotbar().id);
	data.insert("ContainerWidth", width);
	data.insert("ContainerHeight", HOTBAR_SLOT_SIZE);
	data.insert("ContainerOffsetX", 0);
	data.insert("ContainerOffsetY", 0);
	for (const char* key : { "DropContainerIds", "ItemEndDragCallback", "AutomaticTransactions" }) {
		const base::JSONValue& value = gamegui::JsonGui::getValue(hotbar, key);
		if (!value.isType(base::JSONType::None))
			data.insert(key, value);
	}

	base::JSONObject itemSize;
	itemSize.insert("width", HOTBAR_SLOT_SIZE);
	itemSize.insert("height", HOTBAR_SLOT_SIZE);
	data["ItemSize"] = base::JSONValue(std::move(itemSize));

	base::JSONObject box;
	box.insert("Type", "JsonContainerBox");
	box.insert("Skin", "PanelEmpty");
	box.insert("Name", "AutoHotbar");
	box.insert("x", 0);
	box.insert("y", 0);
	box.insert("width", width);
	box.insert("height", HOTBAR_SLOT_SIZE);
	box.insert("NeedKey", false);
	box.insert("NeedMouse", true);
	box.insert("ContainerData", std::move(data));

	base::JSONObject holder;
	holder.insert("Type", "Widget");
	holder.insert("Skin", "PanelEmpty");
	holder.insert("Name", "HotbarContainerHolder");
	holder.insert("x", (rootWidth - width) / 2.0);
	holder.insert("y", rootHeight - HOTBAR_SLOT_SIZE - HOTBAR_MARGIN);
	holder.insert("width", width);
	holder.insert("height", HOTBAR_SLOT_SIZE);
	holder.insert("NeedKey", false);
	holder.insert("NeedMouse", true);
	holder.insert("Childs", base::JSONArray{ base::JSONValue(std::move(box)) });

	base::JSONObject replacement = node.as<base::JSONObject>();
	base::JSONArray childs;
	if (const base::JSONValue& existing = gamegui::JsonGui::getValue(node, "Childs"); existing.isType(base::JSONType::Array))
		childs = existing.as<base::JSONArray>();

	childs.emplace_back(std::move(holder));
	replacement["Childs"] = base::JSONValue(std::move(childs));

	this->expansions_.emplace_back(std::move(replacement));
	return &this->expansions_.back();
}

const base::JSONValue* gamegui::JsonGuiInstance::resolveNode(const base::JSONValue& node, bool isRoot, int depth) {
	const base::JSONValue* current = &node;

	// A SubLayout may lead to another; the nesting limit ends a loop.
	for (int step = depth; current->isType(base::JSONType::Object) && gamegui::JsonGui::getString(*current, "Type", "Widget") == "SubLayout"; ++step) {
		if (step > MAX_DEPTH) {
			LOG_ERROR(CATEGORY_GUI, "JsonGui: Max Depth in JsonLayout {} exceeded.", MAX_DEPTH);
			return nullptr;
		}

		current = this->expandSubLayout(*current);
		if (!current)
			return nullptr;
	}

	if (isRoot && current->isType(base::JSONType::Object))
		current = this->expandHotbar(*current);

	return current;
}

size_t gamegui::JsonGuiInstance::computeHash(const base::JSONValue& node, const MyGUI::IntCoord& coord, bool isRoot) const {
	const auto mix = [](size_t hash, std::string_view text) -> size_t {
		for (const char character : text)
			hash = (hash ^ static_cast<unsigned char>(character)) * 1099511628211ull;

		return (hash ^ 0xFFull) * 1099511628211ull;
	};

	size_t total = 1469598103934665603ull;
	total = mix(total, std::string_view(reinterpret_cast<const char*>(&coord), sizeof(coord)));
	total = mix(total, std::string_view(reinterpret_cast<const char*>(&this->context_.canvasWidth), sizeof(uint32_t)));
	total = mix(total, std::string_view(reinterpret_cast<const char*>(&this->context_.canvasHeight), sizeof(uint32_t)));
	total = mix(total, isRoot ? "root" : "node");

	// Each key counts alone, so that the order of the keys does not.
	std::string propertyValue;
	size_t entries = 0;
	for (const auto& [key, value] : node.as<base::JSONObject>()) {
		if (key == "Childs" || !gamegui::JsonGui::toPropertyValue(value, propertyValue))
			continue;

		entries += mix(mix(1469598103934665603ull, key), propertyValue);
	}

	return total ^ entries;
}

void gamegui::JsonGuiInstance::applyProperties(JsonDomNode& dom, const base::JSONValue& node) {
	MyGUI::Widget* widget = dom.widget;

	const base::JSONObject& object = node.as<base::JSONObject>();

	// Properties depend on each other: a single-line box turns the new lines of its text into spaces for good, a length limit cuts the text that is already there, wrapping applies to the text.
	// The order of the keys is not the order that works for every widget, so each key is set twice and the second round sees what the first one set.
	constexpr int ROUNDS = 2;
	for (int round = 0; round < ROUNDS; ++round) {
		for (const auto& [key, value] : object) {
			if (gamegui::JsonGui::isEngineKey(key) || (dom.behavior && dom.behavior->consumes(key)))
				continue;

			std::string propertyValue;
			if (!gamegui::JsonGui::toPropertyValue(value, propertyValue)) {
				if (round == 0)
					LOG_WARNING(CATEGORY_GUI, "JsonGui: property '{}' of widget '{}' has an unsupported value type.", key, dom.name);

				continue;
			}

			widget->setProperty(key, propertyValue);
		}
	}

	// An image sheet: the size of one tile, then which tile. They need the texture, which is set by now.
	if (MyGUI::ImageBox* image = widget->castType<MyGUI::ImageBox>(false)) {
		// MyGUI cuts the tiles out of the image rectangle, which is one tile big until it is told the whole sheet.
		std::string coordText;
		if (const auto entry = object.find("ImageCoord"); entry != object.end() && gamegui::JsonGui::toPropertyValue(entry->second, coordText)) {
			int left = 0;
			int top = 0;
			int width = 0;
			int height = 0;
			if (std::sscanf(coordText.c_str(), "%d %d %d %d", &left, &top, &width, &height) == 4 && width > 0 && height > 0)
				image->setImageCoord(MyGUI::IntCoord(left, top, width, height));
		} else if (object.find("ImageTile") != object.end()) {
			const MyGUI::IntSize sheet = image->getImageSize();
			if (sheet.width > 0 && sheet.height > 0)
				image->setImageCoord(MyGUI::IntCoord(0, 0, sheet.width, sheet.height));
		}

		std::string tile;
		if (const auto entry = object.find("ImageTile"); entry != object.end() && gamegui::JsonGui::toPropertyValue(entry->second, tile)) {
			int tileWidth = 0;
			int tileHeight = 0;
			if (std::sscanf(tile.c_str(), "%d %d", &tileWidth, &tileHeight) == 2 && tileWidth > 0 && tileHeight > 0)
				image->setImageTile(MyGUI::IntSize(tileWidth, tileHeight));
			else
				LOG_WARNING(CATEGORY_GUI, "JsonGui: ImageTile '{}' of widget '{}' is not \"width height\".", tile, dom.name);
		}

		if (const auto entry = object.find("ImageIndex"); entry != object.end())
			image->setImageIndex(static_cast<size_t>(std::max(0.0, entry->second.getOr(0.0))));
	}

	if (gamegui::JsonGui::getString(node, "Cursor") == "Draggable")
		widget->setUserString("Draggable", "Yes");

	if (gamegui::JsonGui::getBool(node, "PropagateButtonHighlight"))
		widget->setUserString("PropagateButtonHighlight", "true");

	if (const base::JSONValue& depth = gamegui::JsonGui::getValue(node, "RenderDepth"); depth.isType(base::JSONType::Integer) || depth.isType(base::JSONType::FloatingPoint))
		widget->setDepth(depth.getOr(0));
}

void gamegui::JsonGuiInstance::syncEvents(JsonDomNode& dom, const base::JSONValue& node, bool isRoot) {
	WidgetEvents& events = this->widgetEvents_[dom.widget];
	events.name = dom.name;
	events.handlers = {};
	events.clickData = base::JSONValue();

	const base::JSONValue& clickData = gamegui::JsonGui::getValue(node, "onClickData");
	const base::JSONValue* clickDataPointer = clickData.isType(base::JSONType::None) ? nullptr : &clickData;

	for (const auto& [key, value] : node.as<base::JSONObject>()) {
		if (key.starts_with("on") && gamegui::JsonGui::isEngineKey(key) && key != "onClickData")
			this->bindEvent(dom, dom.name, key, value, clickDataPointer, isRoot);
	}

	if (dom.type == "Button") {
		if (!gamegui::JsonGui::getBool(node, "DisableOnClickSound"))
			events.clickEffect = gamegui::JsonGui::getString(node, "OnClickEffect", "Gui - Click");

		if (!gamegui::JsonGui::getBool(node, "DisableOnFocusSound"))
			events.focusEffect = gamegui::JsonGui::getString(node, "OnFocusEffect", "Gui - Highlight");

		if (!dom.isSoundBound) {
			dom.isSoundBound = true;
			dom.widget->eventMouseButtonClick += MyGUI::newDelegate(this, &JsonGuiInstance::onSoundClick);
			dom.widget->eventMouseSetFocus += MyGUI::newDelegate(this, &JsonGuiInstance::onSoundFocus);
		}
	}
}

void gamegui::JsonGuiInstance::syncLayout(JsonDomNode& dom, const base::JSONValue& node) {
	const gamegui::JsonGui::LayoutRule rule = gamegui::JsonGui::toLayoutRule(gamegui::JsonGui::getString(node, "LayoutRule"));

	std::vector<gamegui::JsonGui::FlowItem> flow;
	for (const std::unique_ptr<JsonDomNode>& child : dom.children) {
		if (!child || child->isPopup)
			continue;

		flow.push_back({ child->widget, child->offset, child->horizontalAlign, child->verticalAlign });
	}

	// A parent that stopped laying out its children gives them their own places back.
	if (rule == gamegui::JsonGui::LayoutRule::Absolute && dom.layoutRule != gamegui::JsonGui::LayoutRule::Absolute) {
		for (const gamegui::JsonGui::FlowItem& item : flow)
			item.widget->setPosition(item.offset);
	}

	dom.layoutRule = rule;

	const base::JSONValue& gridItemSize = gamegui::JsonGui::getValue(node, "GridItemSize");
	const MyGUI::IntSize gridSize(
		this->toPixels(static_cast<float>(gamegui::JsonGui::getValue(gridItemSize, "width").getOr(0.0))),
		this->toPixels(static_cast<float>(gamegui::JsonGui::getValue(gridItemSize, "height").getOr(0.0)))
	);

	const base::JSONValue& gridScroll = gamegui::JsonGui::getValue(node, "GridScrollOffset");
	const MyGUI::IntPoint gridScrollOffset(
		this->toPixels(static_cast<float>(gamegui::JsonGui::getValue(gridScroll, "left").getOr(0.0))),
		this->toPixels(static_cast<float>(gamegui::JsonGui::getValue(gridScroll, "top").getOr(0.0)))
	);

	gamegui::JsonGui::applyLayout(dom.widget, rule, flow, gridSize, gridScrollOffset);
}

void gamegui::JsonGuiInstance::syncChildren(JsonDomNode& dom, const base::JSONValue& node, int depth, bool force, MyGUI::Widget* scrollOwner) {
	const base::JSONValue& childs = gamegui::JsonGui::getValue(node, "Childs");
	const size_t count = childs.isType(base::JSONType::Array) ? childs.as<base::JSONArray>().size() : 0;

	// What is left over after the last child of the node is gone.
	while (dom.children.size() > count) {
		if (dom.children.back())
			this->destroyNode(*dom.children.back());

		dom.children.pop_back();
	}

	dom.children.resize(count);

	for (size_t index = 0; index < count; ++index)
		(void)this->syncNode(dom.children[index], childs.as<base::JSONArray>()[index], dom.widget, depth + 1, force, scrollOwner);
}

bool gamegui::JsonGuiInstance::syncNode(std::unique_ptr<JsonDomNode>& slot, const base::JSONValue& rawNode, MyGUI::Widget* parent, int depth, bool force, MyGUI::Widget* scrollOwner) {
	const auto fail = [&]() -> bool {
		if (slot) {
			this->destroyNode(*slot);
			slot.reset();
		}

		return false;
	};

	if (depth > MAX_DEPTH) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: Max Depth in JsonLayout {} exceeded.", MAX_DEPTH);
		return fail();
	}

	if (!rawNode.isType(base::JSONType::Object)) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: Error parsing widget, Widget is not an object.");
		return fail();
	}

	const bool isRoot = !parent;
	const base::JSONValue* resolved = this->resolveNode(rawNode, isRoot, depth);
	if (!resolved || !resolved->isType(base::JSONType::Object))
		return fail();

	const base::JSONValue& node = *resolved;

	const std::string type = gamegui::JsonGui::getString(node, "Type", "Widget");
	const std::string name = gamegui::JsonGui::getString(node, "Name");
	const std::string skin = gamegui::JsonGui::getString(node, "Skin");
	const bool isPopup = parent && gamegui::JsonGui::getBool(node, "Popup");

	// The game refuses a widget without a type or a skin, so the editor does too: a layout that shows here must show there.
	if (gamegui::JsonGui::getString(node, "Type").empty() || skin.empty()) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: Error parsing widget, Widget is missing Type or Skin. : '{}'", name);
		return fail();
	}

	// A widget cannot change its type, skin or name: another one takes its place.
	if (slot && (slot->type != type || slot->skin != skin || slot->name != name || slot->isPopup != isPopup))
		(void)fail();

	const auto units = [&](const char* key, int fallback) -> int {
		const base::JSONValue& value = gamegui::JsonGui::getValue(node, key);
		return this->toPixels(static_cast<float>(value.getOr(static_cast<double>(fallback))));
	};

	const MyGUI::IntCoord coord(units("x", 0), units("y", 0), units("width", DEFAULT_SIZE), units("height", DEFAULT_SIZE));

	bool created = false;
	if (!slot) {
		MyGUI::Widget* widget = isPopup
			? this->createWidget(nullptr, gamegui::JsonGui::getString(node, "Layer", std::string(DEFAULT_POPUP_LAYER)), type, skin, coord, name)
			: this->createWidget(parent, this->settings_.getRootLayer(), type, skin, coord, name);

		if (!widget)
			return false;

		slot = std::make_unique<JsonDomNode>();
		slot->widget = widget;
		slot->type = type;
		slot->skin = skin;
		slot->name = name;
		slot->isPopup = isPopup;
		slot->behavior = createBehavior(*this, widget, type);

		created = true;
	}

	JsonDomNode& dom = *slot;

	const size_t hash = this->computeHash(node, coord, isRoot);
	const bool apply = created || force || hash != dom.hash;
	if (apply) {
		dom.hash = hash;
		dom.offset = coord.point();

		if (isRoot) {
			const std::string anchorName = gamegui::JsonGui::getString(node, "Anchor", "Center");
			std::optional<gamegui::JsonGui::Anchor> anchor = gamegui::JsonGui::toAnchor(anchorName);
			if (!anchor) {
				LOG_ERROR(CATEGORY_GUI, "JsonGui: Invalid GuiAnchorType {}", anchorName);
				anchor = gamegui::JsonGui::Anchor::Center;
			}

			dom.widget->setSize(coord.size());
			gamegui::JsonGui::applyAnchor(dom.widget, *anchor, MyGUI::RenderManager::getInstance().getViewSize(), coord.point());
		} else if (!created) {
			dom.widget->setCoord(coord);
		}

		this->applyProperties(dom, node);

		if (gamegui::JsonGui::getBool(node, "HeightFromText")) {
			if (const MyGUI::TextBox* textBox = dom.widget->castType<MyGUI::TextBox>(false))
				dom.widget->setSize(dom.widget->getWidth(), textBox->getTextSize().height);
		}
	}

	dom.horizontalAlign = gamegui::JsonGui::toCrossAlign(gamegui::JsonGui::getString(node, "HorizontalAlign", "Centered")).value_or(gamegui::JsonGui::CrossAlign::Centered);
	dom.verticalAlign = gamegui::JsonGui::toCrossAlign(gamegui::JsonGui::getString(node, "VerticalAlign", "Left")).value_or(gamegui::JsonGui::CrossAlign::Left);

	this->syncEvents(dom, node, isRoot);

	// A widget under a NeedScroll widget hands the wheel on to it, unless it has a use for the wheel itself.
	const bool needsScroll = gamegui::JsonGui::getBool(node, "NeedScroll");
	MyGUI::Widget* childScrollOwner = needsScroll ? dom.widget : scrollOwner;
	if (scrollOwner) {
		this->scrollOwners_[dom.widget] = scrollOwner;

		if (!dom.isForwardingScroll) {
			dom.isForwardingScroll = true;
			dom.widget->eventMouseWheel += MyGUI::newDelegate(this, &JsonGuiInstance::onScrollForward);
		}
	} else {
		this->scrollOwners_.erase(dom.widget);
	}

	if (dom.behavior)
		dom.behavior->update(node, apply);

	this->syncChildren(dom, node, depth, force, childScrollOwner);
	this->syncLayout(dom, node);

	return true;
}

void gamegui::JsonGuiInstance::destroyNode(JsonDomNode& dom) {
	for (const std::unique_ptr<JsonDomNode>& child : dom.children) {
		if (child)
			this->destroyNode(*child);
	}

	dom.children.clear();
	dom.behavior.reset();

	this->widgetEvents_.erase(dom.widget);
	this->scrollOwners_.erase(dom.widget);

	if (dom.widget) {
		MyGUI::Gui::getInstance().destroyWidget(dom.widget);
		dom.widget = nullptr;
	}
}

void gamegui::JsonGuiInstance::destroyAll() {
	if (this->rootNode_) {
		this->destroyNode(*this->rootNode_);
		this->rootNode_.reset();
	}

	this->root_ = nullptr;
	this->widgetEvents_.clear();
	this->scrollOwners_.clear();

	if (this->dim_) {
		if (MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr())
			gui->destroyWidget(this->dim_);

		this->dim_ = nullptr;
	}
}

void gamegui::JsonGuiInstance::updateDim() {
	if (this->settings_.backgroundAlpha <= 0.0f)
		return;

	if (!this->dim_) {
		const MyGUI::IntSize view = MyGUI::RenderManager::getInstance().getViewSize();
		this->dim_ = MyGUI::Gui::getInstance().createWidgetT("Widget", "WhiteSkin", MyGUI::IntCoord(0, 0, view.width, view.height), MyGUI::Align::Stretch, this->settings_.getRootLayer(), "");
	}

	// The dim sits behind the root, which is made after it, and only takes the mouse if the gui does.
	this->dim_->setColour(MyGUI::Colour::Black);
	this->dim_->setAlpha(this->settings_.backgroundAlpha);
	this->dim_->setNeedMouseFocus(this->settings_.isInteractive);
	this->dim_->setNeedKeyFocus(false);
}

void gamegui::JsonGuiInstance::frameNode(JsonDomNode& dom, float deltaTime) {
	if (dom.behavior)
		dom.behavior->frame(deltaTime);

	for (const std::unique_ptr<JsonDomNode>& child : dom.children) {
		if (child)
			this->frameNode(*child, deltaTime);
	}
}

void gamegui::JsonGuiInstance::onFrameStart(float deltaTime) {
	if (this->rootNode_)
		this->frameNode(*this->rootNode_, deltaTime);
}

bool gamegui::JsonGuiInstance::render(const base::JSONValue& document, bool force) {
	// An empty document never opens the gui.
	if (gamegui::JsonGui::isEmptyDocument(document))
		return false;

	const bool wasActive = this->active_;

	this->expansions_.clear();
	this->closeHandler_.clear();
	this->openHandler_.clear();
	this->rootName_.clear();

	// The dim is made before the root, so that it is behind it.
	if (!this->rootNode_)
		this->updateDim();

	const MyGUI::Widget* previousRoot = this->root_;
	if (!this->syncNode(this->rootNode_, document, nullptr, 0, force, nullptr)) {
		this->destroyAll();
		this->active_ = false;
		return false;
	}

	this->root_ = this->rootNode_->widget;

	// A root that was made again lies above the dim that was made for the one before.
	if (previousRoot && previousRoot != this->root_ && this->dim_) {
		MyGUI::Gui::getInstance().destroyWidget(this->dim_);
		this->dim_ = nullptr;
	}

	if (this->hidden_)
		this->root_->setVisible(false);

	this->active_ = true;

	if (!wasActive && this->settings_.openCloseAudio)
		this->context_.effects.playSound("Gui - MenuOpen");

	if (!wasActive && this->eventSink_ && !this->openHandler_.empty()) {
		GuiEvent event;
		event.type = GuiEventType::Open;
		event.handler = this->openHandler_;
		event.widget = this->rootName_;

		this->context_.events.push(this->eventSink_, std::move(event));
	}

	this->expansions_.clear();
	return true;
}

void gamegui::JsonGuiInstance::close() {
	if (!this->active_)
		return;

	if (this->settings_.openCloseAudio)
		this->context_.effects.playSound("Gui - MenuClose");

	if (this->eventSink_ && !this->closeHandler_.empty()) {
		GuiEvent event;
		event.type = GuiEventType::Close;
		event.handler = this->closeHandler_;
		event.widget = this->rootName_;

		this->context_.events.push(this->eventSink_, std::move(event));
	}

	this->destroyAll();
	this->active_ = false;
}

void gamegui::JsonGuiInstance::setHidden(bool hidden) {
	this->hidden_ = hidden;

	if (this->root_)
		this->root_->setVisible(!hidden);
}

MyGUI::Widget* gamegui::JsonGuiInstance::findWidget(const std::string& name) const {
	return this->root_ ? this->root_->findWidget(name) : nullptr;
}

// Appends the names of `widget` and of its topmost descendant that covers `point`. Returns false if `widget` does not cover it.
static bool collectPathAt(const MyGUI::Widget* widget, const MyGUI::IntPoint& point, std::vector<std::string>& path) {
	if (!widget->getVisible() || !widget->getAbsoluteCoord().inside(point))
		return false;

	path.push_back(widget->getName());

	// The last child is drawn on top.
	for (size_t index = widget->getChildCount(); index-- > 0;) {
		if (collectPathAt(widget->getChildAt(index), point, path))
			break;
	}

	return true;
}

std::vector<std::string> gamegui::JsonGuiInstance::findPathAt(const MyGUI::IntPoint& point) const {
	std::vector<std::string> path;
	if (this->root_)
		(void)collectPathAt(this->root_, point, path);

	return path;
}

MyGUI::Widget* gamegui::JsonGuiInstance::findWidgetByPath(const std::vector<std::string>& names) const {
	MyGUI::Widget* widget = this->root_;
	if (!widget || names.empty() || widget->getName() != names.front())
		return nullptr;

	for (size_t index = 1; index < names.size(); ++index) {
		MyGUI::Widget* next = nullptr;
		for (size_t childIndex = 0; childIndex < widget->getChildCount(); ++childIndex) {
			MyGUI::Widget* child = widget->getChildAt(childIndex);
			if (child->getName() == names[index]) {
				next = child;
				break;
			}
		}

		if (!next)
			return nullptr;

		widget = next;
	}

	return widget;
}

// The behavior of the node of `widget`, or nullptr.
static gamegui::NodeBehavior* findBehaviorIn(const gamegui::JsonDomNode& dom, const MyGUI::Widget* widget) {
	if (dom.widget == widget)
		return dom.behavior.get();

	for (const std::unique_ptr<gamegui::JsonDomNode>& child : dom.children) {
		if (!child)
			continue;

		if (gamegui::NodeBehavior* found = findBehaviorIn(*child, widget))
			return found;
	}

	return nullptr;
}

gamegui::NodeBehavior* gamegui::JsonGuiInstance::findBehavior(const MyGUI::Widget* widget) const {
	return this->rootNode_ ? findBehaviorIn(*this->rootNode_, widget) : nullptr;
}
