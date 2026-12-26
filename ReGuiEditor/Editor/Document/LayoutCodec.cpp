#include "LayoutCodec.hpp" // VCIC-Excluded

#include "LayoutTypes.hpp"

#include <Scripting/Bindings/WrapJson.hpp>
#include <Scripting/LuaUserdata.hpp>

#include <Base/Json/JSONValue.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <LuaJIT/lua.h>

#include <string>
#include <vector>

int editor::LayoutCodec::toAbsoluteIndex(lua_State* L, int index) {
	return index < 0 ? lua_gettop(L) + index + 1 : index;
}

std::string editor::LayoutCodec::readString(lua_State* L, int index, const char* field) {
	lua_getfield(L, index, field);

	std::string value;
	if (lua_type(L, -1) == LUA_TSTRING)
		value.assign(lua_tostring(L, -1), lua_objlen(L, -1));

	lua_pop(L, 1);
	return value;
}

std::string editor::LayoutCodec::readDisplayName(lua_State* L, int index, const std::string& fallback) {
	std::string displayName = readString(L, index, "displayName");
	if (displayName.empty())
		displayName = fallback;

	return displayName;
}

bool editor::LayoutCodec::isIndexable(lua_State* L, int index) {
	return lua_istable(L, index) || lua_isuserdata(L, index);
}

bool editor::LayoutCodec::readBoolean(lua_State* L, int index, const char* field) {
	lua_getfield(L, index, field);
	const bool value = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);

	return value;
}

double editor::LayoutCodec::readNumber(lua_State* L, int index, const char* field) {
	lua_getfield(L, index, field);
	const double value = lua_tonumber(L, -1);
	lua_pop(L, 1);

	return value;
}

bool editor::LayoutCodec::readTreeNode(lua_State* L, int index, LayoutTreeNode& node) {
	if (!lua_istable(L, index) || !lua_checkstack(L, 4))
		return false;

	lua_getfield(L, index, "uniqueId");

	const base::Uuid* uniqueId = scripting::LuaUserdata::test<base::Uuid>(L, -1);
	if (uniqueId)
		node.uniqueId = *uniqueId;

	lua_pop(L, 1);
	if (!uniqueId)
		return false;

	node.type = readString(L, index, "type");
	node.name = readString(L, index, "name");
	node.allowsChildren = true;
	lua_getfield(L, index, "allowsChildren");
	if (lua_type(L, -1) == LUA_TBOOLEAN)
		node.allowsChildren = lua_toboolean(L, -1) != 0;

	lua_pop(L, 1);

	node.typeDisplayName = readString(L, index, "typeDisplayName");
	if (node.typeDisplayName.empty())
		node.typeDisplayName = node.type;

	lua_getfield(L, index, "children");

	bool success = true;
	if (lua_istable(L, -1)) {
		node.children.resize(lua_objlen(L, -1));

		size_t child = 0;
		success = forEachElement(L, -1, [&](int childIndex) -> bool {
			return readTreeNode(L, childIndex, node.children[child++]);
		});
	}

	lua_pop(L, 1);
	return success;
}

std::vector<editor::WidgetTypeInfo> editor::LayoutCodec::readWidgetTypes(lua_State* L, int index) {
	std::vector<WidgetTypeInfo> widgetTypes;
	if (!lua_istable(L, index))
		return widgetTypes;

	forEachElement(L, index, [&](int elementIndex) -> bool {
		if (!lua_istable(L, elementIndex))
			return true;

		WidgetTypeInfo& info = widgetTypes.emplace_back();
		info.type = readString(L, elementIndex, "type");
		info.displayName = readDisplayName(L, elementIndex, info.type);

		info.mod = readString(L, elementIndex, "mod");
		info.description = readString(L, elementIndex, "description");

		const std::string category = readString(L, elementIndex, "category");
		if (!category.empty())
			info.category = category;

		info.isComponent = readBoolean(L, elementIndex, "isComponent");

		return true;
	});

	return widgetTypes;
}

editor::WidgetBounds editor::LayoutCodec::readBounds(lua_State* L, int index) {
	WidgetBounds bounds;
	bounds.x = static_cast<float>(readNumber(L, index, "x"));
	bounds.y = static_cast<float>(readNumber(L, index, "y"));
	bounds.width = static_cast<float>(readNumber(L, index, "width"));
	bounds.height = static_cast<float>(readNumber(L, index, "height"));

	return bounds;
}

editor::PropertyDescriptor editor::LayoutCodec::readPropertyInfo(lua_State* L, int index) {
	PropertyDescriptor property;
	property.name = readString(L, index, "name");
	property.displayName = readDisplayName(L, index, property.name);
	property.description = readString(L, index, "description");
	property.type = readString(L, index, "type");
	property.picker = readString(L, index, "picker");

	lua_getfield(L, index, "min");
	lua_getfield(L, index, "max");
	lua_getfield(L, index, "maxFrom");
	if (lua_isnumber(L, -3) && (lua_isnumber(L, -2) || lua_type(L, -1) == LUA_TSTRING)) {
		property.hasRange = true;
		property.minimum = lua_tonumber(L, -3);
		if (lua_isnumber(L, -2))
			property.maximum = lua_tonumber(L, -2);

		if (lua_type(L, -1) == LUA_TSTRING)
			property.maximumFrom = lua_tostring(L, -1);
	}

	lua_pop(L, 3);

	lua_getfield(L, index, "options");
	if (lua_istable(L, -1)) {
		forEachElement(L, -1, [&](int optionIndex) -> bool {
			if (lua_type(L, optionIndex) == LUA_TSTRING)
				property.options.emplace_back(lua_tostring(L, optionIndex), lua_objlen(L, optionIndex));

			return true;
		});
	}

	lua_pop(L, 1);
	return property;
}

editor::PropertyGroupSchema editor::LayoutCodec::readGroupInfo(lua_State* L, int index) {
	PropertyGroupSchema group;
	group.name = readString(L, index, "name");
	group.displayName = readDisplayName(L, index, group.name);
	group.description = readString(L, index, "description");

	lua_getfield(L, index, "properties");

	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		return group;
	}

	forEachElement(L, -1, [&](int propertyIndex) -> bool {
		if (lua_istable(L, propertyIndex))
			group.properties.push_back(readPropertyInfo(L, propertyIndex));
		
		return true;
	});

	lua_pop(L, 1);
	return group;
}

editor::PropertySchema editor::LayoutCodec::readWidgetInfo(lua_State* L, int index) {
	PropertySchema schema;
	schema.widgetType = readString(L, index, "widgetType");

	lua_getfield(L, index, "properties");
	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		return schema;
	}

	forEachElement(L, -1, [&](int groupIndex) -> bool {
		if (lua_istable(L, groupIndex))
			schema.groups.push_back(readGroupInfo(L, groupIndex));

		return true;
	});

	lua_pop(L, 1);
	return schema;
}

std::vector<const char*> editor::LayoutCodec::getComponentFields(const std::string& type) {
	if (type == "UDim")
		return { "scale", "offset" };

	if (type == "Vector2")
		return { "x", "y" };

	if (type == "Vector3")
		return { "x", "y", "z" };

	if (type == "Color")
		return { "r", "g", "b", "a" };

	return {};
}

bool editor::LayoutCodec::readUDim2(lua_State* L, int index, std::vector<double>& numbers) {
	for (const char* axis : { "x", "y" }) {
		lua_getfield(L, index, axis);

		const bool isUDim = isIndexable(L, -1);
		if (!isUDim) {
			lua_pop(L, 1);
			return false;
		}

		numbers.push_back(LayoutCodec::readNumber(L, -1, "scale"));
		numbers.push_back(LayoutCodec::readNumber(L, -1, "offset"));

		lua_pop(L, 1);
	}

	return true;
}

bool editor::LayoutCodec::readComponents(lua_State* L, int index, const std::string& type, std::vector<double>& numbers) {
	if (!isIndexable(L, index))
		return false;

	if (type == "UDim2")
		return readUDim2(L, index, numbers);

	const std::vector<const char*> fields = getComponentFields(type);
	for (const char* field : fields)
		numbers.push_back(LayoutCodec::readNumber(L, index, field));

	return !fields.empty();
}

void editor::LayoutCodec::readPropertyValue(lua_State* L, int index, const PropertyDescriptor& descriptor, PropertyValue& value) {
	index = toAbsoluteIndex(L, index);

	value.text.clear();
	value.numbers.clear();
	value.boolean = false;

	const int luaType = lua_type(L, index);
	if (descriptor.type == "String" || descriptor.type == "Enum") {
		value.hasValue = luaType == LUA_TSTRING;

		if (value.hasValue)
			value.text = lua_tostring(L, index);
	} else if (descriptor.type == "Float" || descriptor.type == "Integer") {
		value.hasValue = luaType == LUA_TNUMBER;

		if (value.hasValue)
			value.numbers.push_back(lua_tonumber(L, index));
	} else if (descriptor.type == "Boolean") {
		value.hasValue = luaType == LUA_TBOOLEAN;
		value.boolean = value.hasValue && lua_toboolean(L, index) != 0;
	} else {
		value.hasValue = readComponents(L, index, descriptor.type, value.numbers);
	}
}

void editor::LayoutCodec::readPropertyValues(lua_State* L, int index, const PropertySchema& schema, std::vector<PropertyValue>& values) {
	index = toAbsoluteIndex(L, index);

	values.resize(schema.countProperties());

	size_t valueIndex = 0;
	for (const PropertyGroupSchema& group : schema.groups) {
		lua_getfield(L, index, group.name.c_str());

		const bool hasGroup = lua_istable(L, -1);
		for (const PropertyDescriptor& descriptor : group.properties) {
			PropertyValue& value = values[valueIndex++];
			if (!hasGroup) {
				value.hasValue = false;
				continue;
			}

			lua_getfield(L, -1, descriptor.name.c_str());
			readPropertyValue(L, -1, descriptor, value);
			lua_pop(L, 1);
		}

		lua_pop(L, 1);
	}
}

void editor::LayoutCodec::setNumberField(lua_State* L, const char* field, double number) {
	lua_pushnumber(L, number);
	lua_setfield(L, -2, field);
}

double editor::LayoutCodec::getNumber(const PropertyValue& value, size_t index) {
	return index < value.numbers.size() ? value.numbers[index] : 0.0;
}

void editor::LayoutCodec::readCustomProperties(lua_State* L, int index, std::vector<CustomProperty>& properties) {
	properties.clear();
	if (!lua_istable(L, index) || !lua_checkstack(L, 4))
		return;

	(void)forEachElement(L, index, [&](int entry) -> bool {
		CustomProperty property;
		property.name = readString(L, entry, "name");
		property.type = readString(L, entry, "type");

		lua_getfield(L, entry, "value");
		property.value.hasValue = true;
		if (property.type == "Float")
			property.value.numbers.assign(1, lua_tonumber(L, -1));
		else if (property.type == "Boolean")
			property.value.boolean = lua_toboolean(L, -1) != 0;
		else if (lua_type(L, -1) == LUA_TSTRING)
			property.value.text.assign(lua_tostring(L, -1), lua_objlen(L, -1));
		lua_pop(L, 1);

		if (!property.name.empty())
			properties.push_back(std::move(property));

		return true;
	});
}

void editor::LayoutCodec::pushCustomValue(lua_State* L, const std::string& type, const PropertyValue& value) {
	if (type == "Float")
		lua_pushnumber(L, getNumber(value, 0));
	else if (type == "Boolean")
		lua_pushboolean(L, value.boolean);
	else if (type == "Object") {
		base::JSONValue parsed;
		if (base::JSONValue::parse(value.text, parsed))
			scripting::WrapJson::pushJson(L, parsed);
		else
			lua_pushnil(L);
	} else
		lua_pushlstring(L, value.text.data(), value.text.size());
}

bool editor::LayoutCodec::isJsonContainer(const std::string& text) {
	base::JSONValue parsed;
	return base::JSONValue::parse(text, parsed) && (parsed.isType(base::JSONType::Object) || parsed.isType(base::JSONType::Array));
}

void editor::LayoutCodec::pushPropertyValue(lua_State* L, const PropertyDescriptor& descriptor, const PropertyValue& value) {
	if (descriptor.type == "String" || descriptor.type == "Enum") {
		lua_pushlstring(L, value.text.data(), value.text.size());
	} else if (descriptor.type == "Float" || descriptor.type == "Integer") {
		lua_pushnumber(L, getNumber(value, 0));
	} else if (descriptor.type == "Boolean") {
		lua_pushboolean(L, value.boolean);
	} else if (descriptor.type == "UDim2") {
		lua_newtable(L);

		size_t number = 0;
		for (const char* axis : { "x", "y" }) {
			lua_newtable(L);
			
			setNumberField(L, "scale", getNumber(value, number));
			setNumberField(L, "offset", getNumber(value, number + 1));

			lua_setfield(L, -2, axis);

			number += 2;
		}
	} else {
		lua_newtable(L);

		size_t number = 0;
		for (const char* field : getComponentFields(descriptor.type))
			setNumberField(L, field, getNumber(value, number++));
	}
}
