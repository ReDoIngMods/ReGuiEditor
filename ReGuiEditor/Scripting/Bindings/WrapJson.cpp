#include "WrapJson.hpp"

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONObject.hpp>
#include <Base/Json/JSONParserResult.hpp>
#include <Base/Json/JSONValue.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <Platform/FileSystem/FileSystem.hpp>
#include <Scripting/LuaUtil.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <utility>

template <typename... Args>
int scripting::WrapJson::raiseJsonError(lua_State* L, const std::string& error, Args&&... args) {
	std::string message = std::vformat(error, std::make_format_args(args...));
	luaL_where(L, 1);
	lua_pushlstring(L, message.data(), message.size());
	lua_concat(L, 2);

	return lua_error(L);
}

bool scripting::WrapJson::toJson(lua_State* L, int index, base::JSONValue& output, std::string& error) {
	if (index < 0 && index > LUA_REGISTRYINDEX)
		index = lua_gettop(L) + index + 1;

	switch (lua_type(L, index)) {
	case LUA_TBOOLEAN:
		output = lua_toboolean(L, index) != 0;
		return true;
	case LUA_TNUMBER:
		output = lua_tonumber(L, index);
		return true;
	case LUA_TSTRING:
		output = lua_tostring(L, index);
		return true;
	case LUA_TTABLE:
		break;
	case LUA_TUSERDATA:
		// An id of a widget goes through as its text.
		if (const std::optional<base::Uuid> id = LuaUtils::readUuid(L, index))
			output = id->toString();
		else
			output = nullptr;

		return true;
	default:
		output = nullptr;
		return true;
	}

	if (!lua_checkstack(L, 8)) {
		error = "Stack overflow while serializing table.";
		return false;
	}

	const size_t length = lua_objlen(L, index);

	size_t entries = 0;
	lua_pushnil(L);
	while (lua_next(L, index) != 0) {
		++entries;
		lua_pop(L, 1);
	}

	if (entries == length) {
		base::JSONArray array;
		array.reserve(length);

		for (size_t objectIndex = 1; objectIndex <= length; ++objectIndex) {
			lua_rawgeti(L, index, static_cast<int>(objectIndex));

			array.emplace_back();
			const bool success = WrapJson::toJson(L, -1, array.back(), error);

			lua_pop(L, 1);
			if (!success)
				return false;
		}

		output = std::move(array);
		return true;
	}

	base::JSONObject object;

	lua_pushnil(L);
	while (lua_next(L, index) != 0) {
		if (lua_type(L, -2) == LUA_TSTRING) {
			const char* key = lua_tostring(L, -2);

			base::JSONValue child;
			if (!WrapJson::toJson(L, -1, child, error)) {
				lua_pop(L, 2);
				return false;
			}

			object[key] = std::move(child);
		}

		lua_pop(L, 1);
	}

	output = std::move(object);
	return true;
}

void scripting::WrapJson::pushJson(lua_State* L, const base::JSONValue& value) {
	switch (value.getType()) {
	case base::JSONType::Boolean:
		lua_pushboolean(L, value.as<bool>());
		break;
	case base::JSONType::FloatingPoint:
		lua_pushnumber(L, value.as<double>());
		break;
	case base::JSONType::Integer:
		lua_pushinteger(L, value.as<int>());
		break;
	case base::JSONType::String:
		lua_pushstring(L, value.as<std::string>().c_str());
		break;
	case base::JSONType::Object: {
		const base::JSONObject& object = value.as<base::JSONObject>();
		lua_createtable(L, 0, static_cast<int>(object.size()));

		for (const auto& [key, child] : object) {
			if (child.isType(base::JSONType::Null))
				continue;

			lua_pushlstring(L, key.data(), key.size());
			WrapJson::pushJson(L, child);
			lua_rawset(L, -3);
		}

		break;
	}
	case base::JSONType::Array: {
		const base::JSONArray& array = value.as<base::JSONArray>();

		lua_createtable(L, static_cast<int>(array.size()), 0);
		for (size_t index = 0; index < array.size(); ++index) {
			WrapJson::pushJson(L, array[index]);
			lua_rawseti(L, -2, static_cast<int>(index + 1));
		}

		break;
	}
	default:
		lua_pushnil(L);
		break;
	}
}

bool scripting::WrapJson::stringifyJson(lua_State* L, int index, bool pretty, std::string& output, std::string& error) {
	base::JSONValue document;
	if (!WrapJson::toJson(L, index, document, error))
		return false;

	document.dump(output, pretty, '\t');
	return true;
}

int scripting::WrapJson::sm_json_fileExists(lua_State* L) {
	const std::string path = LuaUtils::resolveContentData(L, luaL_checkstring(L, 1));
	lua_pushboolean(L, getEnvironment(L).fileSystem.exists(path));
	return 1;
}

int scripting::WrapJson::sm_json_open(lua_State* L) {
	const std::string path = LuaUtils::resolveContentData(L, luaL_checkstring(L, 1));

	base::JSONValue document;
	if (!getEnvironment(L).fileSystem.readJsonFile(path, document))
		return raiseJsonError(L, "Failed to read or parse JSON file '{}'.", path);

	WrapJson::pushJson(L, document);
	return 1;
}

int scripting::WrapJson::sm_json_parseJsonString(lua_State* L) {
	const char* text = luaL_checkstring(L, 1);

	base::JSONValue document;
	const base::JSONParserResult result = base::JSONValue::parse(text, document);
	if (!result)
		return raiseJsonError(L, "Failed to parse JSON string: {}.", result.createErrorMessage());

	WrapJson::pushJson(L, document);
	return 1;
}

int scripting::WrapJson::sm_json_writeJsonString(lua_State* L) {
	luaL_checktype(L, 1, LUA_TTABLE);

	std::string output;
	std::string error;
	if (!stringifyJson(L, 1, lua_toboolean(L, 2) != 0, output, error))
		return raiseJsonError(L, error);

	lua_pushlstring(L, output.data(), output.size());
	return 1;
}

int scripting::WrapJson::sm_json_save(lua_State* L) {
	luaL_checktype(L, 1, LUA_TTABLE);
	const std::string path = LuaUtils::resolveContentData(L, luaL_checkstring(L, 2));

	std::string output;
	std::string error;
	if (!stringifyJson(L, 1, false, output, error))
		return raiseJsonError(L, error);

	if (!getEnvironment(L).fileSystem.writeFile(path, output.data(), output.size()))
		return raiseJsonError(L, "Failed to write JSON file '{}'.", path);

	return 0;
}

void scripting::WrapJson::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "fileExists",      sm_json_fileExists },
		{ "open",            sm_json_open },
		{ "parseJsonString", sm_json_parseJsonString },
		{ "writeJsonString", sm_json_writeJsonString },
		{ "save",            sm_json_save },

		{ nullptr, nullptr }
	};

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	lua_setfield(L, -2, "json");
}

