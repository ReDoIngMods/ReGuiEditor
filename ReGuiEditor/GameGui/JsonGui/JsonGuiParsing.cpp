#include "JsonGuiParsing.hpp" // VCIC-Excluded

#include "JsonGuiTypes.hpp"

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONObject.hpp>
#include <Base/Json/JSONValue.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <string>
#include <string_view>
#include <utility>


constexpr std::array<std::string_view, 8> RESERVED_KEYS = { "Type", "Skin", "Name", "x", "y", "width", "height", "Childs" };

constexpr auto HANDLED_KEYS = std::to_array<std::string_view>({
	"Anchor",             "LayoutRule",          "GridItemSize",   "HorizontalAlign",   "VerticalAlign",
	"RenderDepth",        "Layer",               "Hotbar",         "ToolTip",           "Popup",
	"Cursor",             "DisableOnFocusSound", "HeightFromText", "BottomAnchored",    "GridScrollOffset",
	"NeedScroll",         "CropEffect",          "CroppingWidget", "Effects",           "ContainerData",
	"BlueprintPreview",   "ItemPreview",         "SubLayoutPath",  "RotatingSkinAngle", "RotatingSkinCenterX",
	"RotatingSkinCenterY"
});

struct EventKey {
	std::string_view key;
	gamegui::GuiEventType type;
};

constexpr auto EVENT_KEYS = std::to_array<EventKey>({
	{"onClick",      gamegui::GuiEventType::Click     },
	{"onPressed",    gamegui::GuiEventType::Pressed   },
	{"onReleased",   gamegui::GuiEventType::Released  },
	{"onDrag",       gamegui::GuiEventType::Drag      },
	{"onMouseWheel", gamegui::GuiEventType::MouseWheel},
	{"onTextEdit",   gamegui::GuiEventType::TextEdit  },
	{"onTextEnter",  gamegui::GuiEventType::TextEnter }
});

bool gamegui::JsonGui::isReservedKey(std::string_view key) {
	return std::find(RESERVED_KEYS.begin(), RESERVED_KEYS.end(), key) != RESERVED_KEYS.end();
}

bool gamegui::JsonGui::isHandledKey(std::string_view key) {
	return std::find(HANDLED_KEYS.begin(), HANDLED_KEYS.end(), key) != HANDLED_KEYS.end();
}

bool gamegui::JsonGui::isEventKey(std::string_view key) {
	return key.size() > 2 && key.starts_with("on") && std::isupper(static_cast<unsigned char>(key[2]));
}

bool gamegui::JsonGui::toEventType(std::string_view key, gamegui::GuiEventType& type) {
	for (const EventKey& entry : EVENT_KEYS) {
		if (entry.key != key)
			continue;

		type = entry.type;
		return true;
	}

	return false;
}

bool gamegui::JsonGui::toPropertyValue(const base::JSONValue& value, std::string& output) {
	switch (value.getType()) {
	case base::JSONType::String:
		output = value.as<std::string>();
		return true;
	case base::JSONType::Boolean:
		output = value.as<bool>() ? "true" : "false";
		return true;
	case base::JSONType::Integer:
	case base::JSONType::FloatingPoint:
		output = std::format("{}", value.getOr(0.0));
		return true;
	default:
		return false;
	}
}

const base::JSONValue& gamegui::JsonGui::getValue(const base::JSONValue& node, const std::string& key) {
	static const base::JSONValue none;
	if (!node.isType(base::JSONType::Object))
		return none;

	const base::JSONObject& object = node.as<base::JSONObject>();
	const auto iterator = object.find(key);
	return iterator != object.end() ? iterator->second : none;
}

std::string gamegui::JsonGui::getString(const base::JSONValue& node, const std::string& key, std::string fallback) {
	const base::JSONValue& value = gamegui::JsonGui::getValue(node, key);
	return value.isType(base::JSONType::String) ? value.as<std::string>() : std::move(fallback);
}
