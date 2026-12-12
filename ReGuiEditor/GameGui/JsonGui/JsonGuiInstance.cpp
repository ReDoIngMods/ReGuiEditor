#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "JsonGuiInstance.hpp"

#include <Platform/FileSystem/FileSystem.hpp>

#include "JsonGuiLayout.hpp"
#include "JsonGuiOverlay.hpp"
#include "JsonGuiParsing.hpp"

#include <Base/Json/JSONValue.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_RenderManager.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONObject.hpp>

#include <cmath>
#include <exception>
#include <string>
#include <string_view>
#include <utility>
#include <vector>


constexpr int MAX_BUILD_DEPTH = 1024;

using EventBinding = std::pair<std::string_view, const base::JSONValue*>;

[[nodiscard]] static MyGUI::Widget* createWidget(MyGUI::Widget* parent, const std::string& layer, const std::string& type, const std::string& skin, const MyGUI::IntCoord& coord, const std::string& name) {
	try {
		if (parent)
			return parent->createWidgetT(type, skin, coord, MyGUI::Align::Default, name);

		return MyGUI::Gui::getInstance().createWidgetT(type, skin, coord, MyGUI::Align::Default, layer, name);
	} catch (const std::exception& exception) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: failed to create widget '{}' ({}): {}", name.c_str(), type.c_str(), exception.what());
		return nullptr;
	}
}

static void applyAlignment(MyGUI::Widget* widget, const base::JSONValue& node) {
	const base::JSONValue& horizontalAlign = gamegui::JsonGui::getValue(node, "HorizontalAlign");
	const base::JSONValue& verticalAlign = gamegui::JsonGui::getValue(node, "VerticalAlign");
	if (!horizontalAlign.isType(base::JSONType::String) && !verticalAlign.isType(base::JSONType::String))
		return;

	widget->setAlign(gamegui::JsonGui::toAlign(gamegui::JsonGui::getString(node, "HorizontalAlign"), gamegui::JsonGui::getString(node, "VerticalAlign")));
}

static void applyNodeAnchor(MyGUI::Widget* widget, const base::JSONValue& node, MyGUI::Widget* parent, const MyGUI::IntCoord& coord) {
	const base::JSONValue& anchor = gamegui::JsonGui::getValue(node, "Anchor");
	if (!anchor.isType(base::JSONType::String))
		return;

	const MyGUI::IntSize parentSize = parent ? parent->getClientCoord().size() : MyGUI::RenderManager::getInstance().getViewSize();
	gamegui::JsonGui::applyAnchor(widget, anchor.as<std::string>(), parentSize, coord.point());
}

static void applyProperties(MyGUI::Widget* widget, const base::JSONValue& node, const std::string& name, std::vector<EventBinding>& events) {
	std::string propertyValue;
	for (const auto& [key, value] : node.as<base::JSONObject>()) {
		if (gamegui::JsonGui::isReservedKey(key) || gamegui::JsonGui::isHandledKey(key))
			continue;

		if (gamegui::JsonGui::isEventKey(key)) {
			events.emplace_back(key, &value);
			continue;
		}

		if (!gamegui::JsonGui::toPropertyValue(value, propertyValue)) {
			if (!value.isType(base::JSONType::Null))
				LOG_WARNING(CATEGORY_GUI, "JsonGui: property '{}' of widget '{}' has an unsupported value type.", key.c_str(), name.c_str());

			continue;
		}

		widget->setProperty(key, propertyValue);
	}
}

bool gamegui::JsonGuiInstance::loadSubLayout(const std::string& path, int depth, base::JSONValue& output) const {
	if (path.empty()) {
		LOG_WARNING(CATEGORY_GUI, "JsonGui: SubLayout has no 'SubLayoutPath'.");
		return false;
	}

	if (depth >= MAX_BUILD_DEPTH) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: SubLayout '{}' exceeds the maximum nesting depth.", path.c_str());
		return false;
	}

	if (!this->context_.fileSystem.readJsonFile(path, output)) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: failed to read or parse SubLayout '{}'.", path);
		return false;
	}

	return true;
}

MyGUI::Widget* gamegui::JsonGuiInstance::build(const base::JSONValue& node, MyGUI::Widget* parent, int depth) {
	if (!node.isType(base::JSONType::Object)) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: widget node is not an object.");
		return nullptr;
	}

	const std::string type = gamegui::JsonGui::getString(node, "Type", "Widget");
	const std::string name = gamegui::JsonGui::getString(node, "Name");

	base::JSONValue subLayout;
	const bool hasSubLayout = type == "SubLayout" && loadSubLayout(gamegui::JsonGui::getString(node, "SubLayoutPath"), depth, subLayout);

	const std::string skin = hasSubLayout ? "PanelEmpty" : gamegui::JsonGui::getString(node, "Skin");
	const base::JSONValue& sizeSource = hasSubLayout ? subLayout : node;

	float screenWidth = static_cast<float>(this->context_.canvasWidth);
	float screenHeight = static_cast<float>(this->context_.canvasHeight);

	float scaleX = screenWidth / 1280;
	float scaleY = screenHeight / 720;

	// Layouts may hold fractions (an anchor or a scale resolves to one), so read doubles: reading an int would turn 12.5 into 0.
	const auto scaled = [](const base::JSONValue& value, float scale) -> int {
		return static_cast<int>(std::ceil(static_cast<float>(value.getOr(0.0)) * scale));
	};

	const MyGUI::IntCoord coord(
		scaled(gamegui::JsonGui::getValue(node, "x"), scaleX),
		scaled(gamegui::JsonGui::getValue(node, "y"), scaleY),
		scaled(gamegui::JsonGui::getValue(sizeSource, "width"), scaleX),
		scaled(gamegui::JsonGui::getValue(sizeSource, "height"), scaleY)
	);

	MyGUI::Widget* widget = createWidget(parent, this->settings_.layer, type, skin, coord, name);
	if (!widget)
		return nullptr;

	if (gamegui::JsonGui::isBlankSkin(skin) && parent)
		gamegui::JsonGui::addBlankSkinOverlay(widget, skin);

	applyAlignment(widget, node);
	applyNodeAnchor(widget, node, parent, coord);

	std::vector<EventBinding> events;
	applyProperties(widget, node, name, events);

	for (const auto& [key, value] : events)
		this->bindEvent(widget, name, key, *value, depth == 0);

	std::vector<const base::JSONValue*> childNodes;
	const base::JSONValue& childs = gamegui::JsonGui::getValue(node, "Childs");
	if (childs.isType(base::JSONType::Array)) {
		for (const base::JSONValue& child : childs.as<base::JSONArray>())
			childNodes.push_back(&child);
	}

	if (hasSubLayout)
		childNodes.push_back(&subLayout);

	std::vector<gamegui::JsonGui::FlowItem> flow;
	for (const base::JSONValue* child : childNodes) {
		MyGUI::Widget* built = this->build(*child, widget, depth + 1);
		if (!built || gamegui::JsonGui::getValue(*child, "Anchor").isType(base::JSONType::String))
			continue;

		flow.emplace_back(built, built->getPosition());
	}

	const base::JSONValue& gridItemSize = gamegui::JsonGui::getValue(node, "GridItemSize");
	const MyGUI::IntSize gridSize(
		static_cast<int>(std::ceil(gamegui::JsonGui::getValue(gridItemSize, "width").getOr(0) * scaleX)),
		static_cast<int>(std::ceil(gamegui::JsonGui::getValue(gridItemSize, "height").getOr(0) * scaleY))
	);

	gamegui::JsonGui::applyLayout(widget, gamegui::JsonGui::toLayoutRule(gamegui::JsonGui::getString(node, "LayoutRule")), flow, gridSize);
	return widget;
}

void gamegui::JsonGuiInstance::destroyRoot() {
	this->widgetEvents_.clear();

	if (this->root_) {
		MyGUI::Gui& gui = MyGUI::Gui::getInstance();
		gui.destroyWidget(this->root_);

		this->root_ = nullptr;
	}
}

bool gamegui::JsonGuiInstance::render(const base::JSONValue& document) {
	this->destroyRoot();

	this->closeHandler_.clear();
	this->rootName_.clear();

	this->root_ = this->build(document, nullptr, 0);
	if (!this->root_) {
		this->active_ = false;
		return false;
	}

	this->root_->setVisible(!this->hidden_);
	this->active_ = true;

	return true;
}

void gamegui::JsonGuiInstance::close() {
	this->destroyRoot();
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
