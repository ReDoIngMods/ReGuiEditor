#include "JsonGuiParsing.hpp" // VCIC-Excluded

#include "JsonGuiTypes.hpp"

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONObject.hpp>
#include <Base/Json/JSONValue.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <string_view>
#include <utility>


// The structural keys and the engine's own keys of WidgetDOM, in the order the game lists them.
constexpr auto ENGINE_KEYS = std::to_array<std::string_view>({
	"Type", "Skin", "Name", "LayoutRule", "Effects", "ContainerData",

	"x", "y", "width", "height", "Childs",
	"onClick", "onClickData", "onClose", "onOpen",
	"SubLayoutPath", "HorizontalAlign", "VerticalAlign",
	"GridItemSize", "GridScrollOffset", "BottomAnchored",
	"onTextEdit", "onTextEnter", "onPressed", "onReleased", "onDrag",
	"onSliderChanged", "onSliderReleased", "onMouseWheel",
	"PropagateButtonHighlight", "CaptionDisableReplacing",
	"RotatingSkinAngle", "RotatingSkinCenterX", "RotatingSkinCenterY",
	"Popup", "RenderDepth", "Layer", "Cursor", "BlueprintPreview",
	"CropEffect", "InEffectLayer", "NeedScroll",
	"Hotbar", "HotbarSettings", "Anchor", "CroppingWidget", "HeightFromText",
	"DisableOnFocusSound", "OnFocusEffect", "DisableOnClickSound", "OnClickEffect",
	"MaxTextWidth", "MaxTextWidthFontOverride",
	"ImageCoord", "ImageTile", "ImageIndex"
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

bool gamegui::JsonGui::isEngineKey(std::string_view key) {
	return std::find(ENGINE_KEYS.begin(), ENGINE_KEYS.end(), key) != ENGINE_KEYS.end();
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
	case base::JSONType::Null:
		output.clear();
		return true;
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

double gamegui::JsonGui::getNumber(const base::JSONValue& node, const std::string& key, double fallback) {
	double number = 0.0;
	return gamegui::JsonGui::getValue(node, key).get<double>(number) ? number : fallback;
}

bool gamegui::JsonGui::getBool(const base::JSONValue& node, const std::string& key, bool fallback) {
	const base::JSONValue& value = gamegui::JsonGui::getValue(node, key);
	return value.isType(base::JSONType::Boolean) ? value.as<bool>() : fallback;
}

bool gamegui::JsonGui::isEmptyDocument(const base::JSONValue& document) {
	if (document.isType(base::JSONType::Object))
		return document.as<base::JSONObject>().empty();

	if (document.isType(base::JSONType::Array))
		return document.as<base::JSONArray>().empty();

	return document.isType(base::JSONType::Null) || document.isType(base::JSONType::None);
}
