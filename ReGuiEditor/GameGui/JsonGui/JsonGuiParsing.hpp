#pragma once
#include "JsonGuiTypes.hpp"

#include <Base/Json/JSONValue.hpp>

#include <string>
#include <string_view>

namespace gamegui {
	namespace JsonGui {
		// The keys the engine handles itself: they are never passed on to MyGUI.
		[[nodiscard]] bool isEngineKey(std::string_view key);

		[[nodiscard]] bool toEventType(std::string_view key, GuiEventType& type);

		// A scalar as the string MyGUI's setProperty takes. Null is an empty string.
		[[nodiscard]] bool toPropertyValue(const base::JSONValue& value, std::string& output);

		[[nodiscard]] const base::JSONValue& getValue(const base::JSONValue& node, const std::string& key);
		[[nodiscard]] std::string getString(const base::JSONValue& node, const std::string& key, std::string fallback = "");
		[[nodiscard]] double getNumber(const base::JSONValue& node, const std::string& key, double fallback = 0.0);
		[[nodiscard]] bool getBool(const base::JSONValue& node, const std::string& key, bool fallback = false);

		// Null, or an object or array without elements: what render does not open a gui for.
		[[nodiscard]] bool isEmptyDocument(const base::JSONValue& document);
	}
}
