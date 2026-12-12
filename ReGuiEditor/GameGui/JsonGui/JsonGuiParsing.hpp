#pragma once
#include "JsonGuiTypes.hpp"

#include <Base/Json/JSONValue.hpp>

#include <string>
#include <string_view>

namespace gamegui {
	namespace JsonGui {
		[[nodiscard]] bool isReservedKey(std::string_view key);
		[[nodiscard]] bool isHandledKey(std::string_view key);

		[[nodiscard]] bool isEventKey(std::string_view key);
		[[nodiscard]] bool toEventType(std::string_view key, GuiEventType& type);

		[[nodiscard]] bool toPropertyValue(const base::JSONValue& value, std::string& output);

		[[nodiscard]] const base::JSONValue& getValue(const base::JSONValue& node, const std::string& key);
		[[nodiscard]] std::string getString(const base::JSONValue& node, const std::string& key, std::string fallback = "");
	}
}
