#pragma once
#include "LayoutTypes.hpp"

#include <LuaJIT/lua.h>

#include <string>
#include <vector>

namespace editor {
	class LayoutCodec final {
		[[nodiscard]] static int toAbsoluteIndex(lua_State* L, int index);

		template <typename Visitor>
		static bool forEachElement(lua_State* L, int index, Visitor visit) {
			index = toAbsoluteIndex(L, index);

			const int count = static_cast<int>(lua_objlen(L, index));
			for (int element = 1; element <= count; ++element) {
				lua_rawgeti(L, index, element);
				const bool shouldContinue = visit(lua_gettop(L));
				lua_pop(L, 1);

				if (!shouldContinue)
					return false;
			}

			return true;
		}

		[[nodiscard]] static std::string readString(lua_State* L, int index, const char* field);
		[[nodiscard]] static std::string readDisplayName(lua_State* L, int index, const std::string& fallback);
		[[nodiscard]] static bool isIndexable(lua_State* L, int index);
		[[nodiscard]] static PropertyDescriptor readPropertyInfo(lua_State* L, int index);
		[[nodiscard]] static PropertyGroupSchema readGroupInfo(lua_State* L, int index);
		[[nodiscard]] static std::vector<const char*> getComponentFields(const std::string& type);
		[[nodiscard]] static bool readUDim2(lua_State* L, int index, std::vector<double>& numbers);
		[[nodiscard]] static bool readComponents(lua_State* L, int index, const std::string& type, std::vector<double>& numbers);
		static void readPropertyValue(lua_State* L, int index, const PropertyDescriptor& descriptor, PropertyValue& value);
		static void setNumberField(lua_State* L, const char* field, double number);
		[[nodiscard]] static double getNumber(const PropertyValue& value, size_t index);
	public:
		LayoutCodec() = delete;

		[[nodiscard]] static bool readBoolean(lua_State* L, int index, const char* field);
		[[nodiscard]] static double readNumber(lua_State* L, int index, const char* field);

		// False if a node has no Uuid `uniqueId`.
		[[nodiscard]] static bool readTreeNode(lua_State* L, int index, LayoutTreeNode& node);

		[[nodiscard]] static std::vector<WidgetTypeInfo> readWidgetTypes(lua_State* L, int index);

		[[nodiscard]] static WidgetBounds readBounds(lua_State* L, int index);

		[[nodiscard]] static PropertySchema readWidgetInfo(lua_State* L, int index);

		// Writes one entry per property of `schema` in flat order. Existing entries are overwritten in place so their buffers are reused.
		static void readPropertyValues(lua_State* L, int index, const PropertySchema& schema, std::vector<PropertyValue>& values);

		// Pushes `value` in the shape setWidgetProperty expects for `descriptor`.
		static void pushPropertyValue(lua_State* L, const PropertyDescriptor& descriptor, const PropertyValue& value);

		// Reads the list getCustomProperties returns.
		static void readCustomProperties(lua_State* L, int index, std::vector<CustomProperty>& properties);

		// Pushes the plain Lua value of a custom property of `type` ("String", "Float", "Boolean" or "Object").
		// An Object is parsed from value.text; nil is pushed when the text is not valid JSON.
		static void pushCustomValue(lua_State* L, const std::string& type, const PropertyValue& value);

		// Whether `text` is a JSON object or array, the values an Object custom property can hold.
		[[nodiscard]] static bool isJsonContainer(const std::string& text);
	};
}
