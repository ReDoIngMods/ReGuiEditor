#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "JsonGuiInstance.hpp"

#include <GameGui/Containers/ContainerRegistry.hpp>
#include <Platform/FileSystem/FileSystem.hpp>

#include "JsonGuiLayout.hpp"
#include "JsonGuiOverlay.hpp"
#include "JsonGuiParsing.hpp"

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONObject.hpp>
#include <Base/Json/JSONValue.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_RenderManager.h>
#include <MyGui/MyGUI_SkinManager.h>
#include <MyGui/MyGUI_TextBox.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>
#include <MyGui/MyGUI_WidgetManager.h>

#include <algorithm>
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

[[nodiscard]] static MyGUI::Widget* createWidget(MyGUI::Widget* parent, const std::string& layer, const std::string& type, const std::string& skin, const MyGUI::IntCoord& coord, const std::string& name) {
	try {
		if (parent)
			return parent->createWidgetT(type, skin, coord, MyGUI::Align::Default, name);

		return MyGUI::Gui::getInstance().createWidgetT(type, skin, coord, MyGUI::Align::Default, layer, name);
	} catch (const std::exception& exception) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: Error parsing widget : '{}' ({}): {}", name, type, exception.what());
		return nullptr;
	}
}

static void applyAlignment(MyGUI::Widget* widget, const base::JSONValue& node) {
	const base::JSONValue& horizontalAlign = gamegui::JsonGui::getValue(node, "HorizontalAlign");
	const base::JSONValue& verticalAlign = gamegui::JsonGui::getValue(node, "VerticalAlign");
	if (!horizontalAlign.isType(base::JSONType::String) && !verticalAlign.isType(base::JSONType::String))
		return;

	const auto forward = [&](const std::string& key, const base::JSONValue& value) -> void {
		std::string propertyValue;
		if (!gamegui::JsonGui::toPropertyValue(value, propertyValue)) {
			LOG_WARNING(CATEGORY_GUI, "JsonGui: property '{}' of widget '{}' has an unsupported value type.", key, dom.name);
			return;
		}

		widget->setProperty(key, propertyValue);
	};

	const base::JSONObject& object = node.as<base::JSONObject>();

	// The length limit comes first, so that the caption is not cut by a limit that is set after it.
	if (const auto limit = object.find("MaxTextLength"); limit != object.end())
		forward(limit->first, limit->second);

	for (const auto& [key, value] : object) {
		if (key == "MaxTextLength" || gamegui::JsonGui::isEngineKey(key) || (dom.behavior && dom.behavior->consumes(key)))
			continue;

		// The wrapping applies to the caption, so it is set again once everything is in.
		if (key == "WordWrap")
			wordWrap = &value;

		forward(key, value);
	}

	if (wordWrap)
		forward("WordWrap", *wordWrap);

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

		if (gamegui::JsonGui::isBlankSkin(skin) && parent)
			gamegui::JsonGui::addBlankSkinOverlay(widget, skin);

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
