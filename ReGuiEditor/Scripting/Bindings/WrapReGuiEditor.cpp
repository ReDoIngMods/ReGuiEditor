#include "WrapReGuiEditor.hpp"

#include "WrapJson.hpp"

#include <Base/Json/JSONValue.hpp>

#include <Platform/FileSystem/FileSystem.hpp>
#include <Scripting/Api/ApiRegistry.hpp>
#include <Scripting/LuaUtil.hpp>

#include <MyGui/MyGUI_XmlDocument.h>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <sstream>
#include <string>

void scripting::WrapReGuiEditor::pushElement(lua_State* L, MyGUI::xml::Element* element) {
	lua_createtable(L, 0, 4);

	lua_pushstring(L, element->getName().c_str());
	lua_setfield(L, -2, "name");

	lua_pushstring(L, element->getContent().c_str());
	lua_setfield(L, -2, "content");

	lua_createtable(L, 0, static_cast<int>(element->getAttributes().size()));
	for (const auto& [key, value] : element->getAttributes()) {
		lua_pushstring(L, value.c_str());
		lua_setfield(L, -2, key.c_str());
	}
	lua_setfield(L, -2, "attributes");

	lua_newtable(L);
	int index = 1;
	MyGUI::xml::ElementEnumerator enumerator = element->getElementEnumerator();
	while (enumerator.next()) {
		scripting::WrapReGuiEditor::pushElement(L, enumerator.current());
		lua_rawseti(L, -2, index++);
	}
	lua_setfield(L, -2, "children");
}

int scripting::WrapReGuiEditor::xml_parse(lua_State* L) {
	std::istringstream stream(luaL_checkstring(L, 1));

	MyGUI::xml::Document document;
	if (!document.open(stream))
		return luaL_error(L, "Invalid XML: %s", document.getLastError().c_str());

	MyGUI::xml::Element* root = document.getRoot();
	if (!root)
		return luaL_error(L, "The XML has no root element.");

	scripting::WrapReGuiEditor::pushElement(L, root);
	return 1;
}

int scripting::WrapReGuiEditor::fs_exists(lua_State* L) {
	const std::string path = LuaUtils::resolveContentData(L, luaL_checkstring(L, 1));
	lua_pushboolean(L, getEnvironment(L).fileSystem.exists(path));
	return 1;
}

int scripting::WrapReGuiEditor::fs_readText(lua_State* L) {
	const std::string path = LuaUtils::resolveContentData(L, luaL_checkstring(L, 1));

	std::string text;
	if (!getEnvironment(L).fileSystem.readTextFile(path, text))
		return luaL_error(L, "Failed to read '%s'.", path.c_str());

	lua_pushlstring(L, text.data(), text.size());
	return 1;
}

int scripting::WrapReGuiEditor::fs_writeText(lua_State* L) {
	const std::string path = LuaUtils::resolveContentData(L, luaL_checkstring(L, 1));

	size_t length = 0;
	const char* text = luaL_checklstring(L, 2, &length);

	if (platform::FileSystem::isGameDirectory(path))
		return luaL_error(L, "The game's own files are read-only. Choose a mod folder.");

	if (!getEnvironment(L).fileSystem.writeFile(path, text, length))
		return luaL_error(L, "Failed to write '%s'.", path.c_str());

	return 0;
}

void scripting::WrapReGuiEditor::declareNativeOperations(scripting::ApiRegistry& api) {
	const auto add = [&api](const char* name, const char* description, std::vector<ApiParam> params, const char* returns, const char* returnsDescription, lua_CFunction function) -> void {
		ApiOperation operation;
		operation.name = name;
		operation.description = description;
		operation.params = std::move(params);
		operation.returns = returns;
		operation.returnsDescription = returnsDescription;
		operation.nativeFunction = reinterpret_cast<void*>(function);
		api.add(std::move(operation));
	};

	add("xml.parse", "Reads XML text into a tree of elements.", { { "xml", "string", "The XML text." } },
		"{ name: string, content: string, attributes: table<string, string>, children: table[] }", "The root element.", xml_parse);

	add("fs.exists", "Whether a file or folder exists. Content paths such as $CONTENT_DATA work.", { { "path", "string", "The path." } }, "boolean", "", fs_exists);
	add("fs.readText", "Reads a text file. Errors when it cannot be read.", { { "path", "string", "The path." } }, "string", "The text of the file.", fs_readText);
	add("fs.writeText", "Writes a text file. The game's own files are read-only.", { { "path", "string", "The path." }, { "text", "string", "The text to write." } }, "", "", fs_writeText);
}

int scripting::WrapReGuiEditor::invokeOperation(lua_State* L) {
	const ApiRegistry& api = getEnvironment(L).api;

	const ApiOperation* operation = api.find(lua_tostring(L, lua_upvalueindex(1)));
	if (!operation) {
		lua_pushfstring(L, "The editor has no operation '%s'.", lua_tostring(L, lua_upvalueindex(1)));
		return -1;
	}

	const int count = lua_gettop(L);
	base::JSONObject arguments;

	const bool takesTableFirst = !operation->params.empty() && (operation->params.front().type == "object" || operation->params.front().type == "array" || operation->params.front().type == "any");
	if (count == 1 && lua_istable(L, 1) && !takesTableFirst) {
		base::JSONValue named;
		std::string error;
		if (!WrapJson::toJson(L, 1, named, error)) {
			lua_pushstring(L, error.c_str());
			return -1;
		}

		if (base::JSONObject* object = named.get<base::JSONObject>())
			arguments = std::move(*object);
		else if (const base::JSONArray* array = named.get<base::JSONArray>(); !array || !array->empty()) {
			lua_pushfstring(L, "%s takes its parameters by name in a table, or in order.", operation->name.c_str());
			return -1;
		}
	} else {
		if (operation->isNamedOnly() && count > 0) {
			lua_pushfstring(L, "%s takes its parameters by name, in one table.", operation->name.c_str());
			return -1;
		}

		if (static_cast<size_t>(count) > operation->params.size()) {
			lua_pushfstring(L, "%s takes %d parameters, %d were given.", operation->name.c_str(), static_cast<int>(operation->params.size()), count);
			return -1;
		}

		for (int index = 1; index <= count; ++index) {
			if (lua_isnil(L, index))
				continue;

			base::JSONValue value;
			std::string error;
			if (!WrapJson::toJson(L, index, value, error)) {
				lua_pushstring(L, error.c_str());
				return -1;
			}

			arguments[operation->params[static_cast<size_t>(index - 1)].name] = std::move(value);
		}
	}

	const ApiResult result = api.invoke(*operation, base::JSONValue(std::move(arguments)));
	if (!result.isOk()) {
		lua_pushstring(L, result.error.c_str());
		return -1;
	}

	if (result.value.isType(base::JSONType::None) || result.value.isType(base::JSONType::Null))
		return 0;

	WrapJson::pushJson(L, result.value);

	if (!result.images.empty() && lua_istable(L, -1)) {
		lua_createtable(L, static_cast<int>(result.images.size()), 0);
		int position = 1;
		for (const ApiImage& image : result.images) {
			lua_createtable(L, 0, 2);
			lua_pushstring(L, image.mimeType.c_str());
			lua_setfield(L, -2, "mimeType");
			lua_pushlstring(L, image.data.data(), image.data.size());
			lua_setfield(L, -2, "data");
			lua_rawseti(L, -2, position++);
		}

		lua_setfield(L, -2, "images");
	}

	return 1;
}

// Lua raises an error by unwinding the stack, so no object that needs its destructor may be alive when it does: the work happens in `invokeOperation`, which only reports.
int scripting::WrapReGuiEditor::api_call(lua_State* L) {
	const int results = invokeOperation(L);
	if (results < 0)
		return lua_error(L);

	return results;
}

int scripting::WrapReGuiEditor::reguieditor_index(lua_State* L) {
	if (lua_type(L, 2) != LUA_TSTRING)
		return 0;

	const std::string space = lua_tostring(L, 2);
	const ApiRegistry& api = getEnvironment(L).api;

	bool found = false;
	lua_newtable(L);
	for (const ApiOperation& operation : api.getAll()) {
		if (operation.isNative() || operation.getNamespace() != space)
			continue;

		found = true;
		lua_pushstring(L, operation.name.c_str());
		lua_pushcclosure(L, api_call, 1);
		lua_setfield(L, -2, operation.getFunction().c_str());
	}

	if (!found) {
		lua_pop(L, 1);
		lua_pushnil(L);
	}

	return 1;
}

void scripting::WrapReGuiEditor::wrap(lua_State* L) {
	ApiRegistry& api = getEnvironment(L).api;
	declareNativeOperations(api);

	lua_getglobal(L, "reguieditor");

	for (const std::string& space : api.getNamespaces()) {
		lua_newtable(L);
		for (const ApiOperation& operation : api.getAll()) {
			if (!operation.isNative() || operation.getNamespace() != space)
				continue;

			lua_pushcfunction(L, reinterpret_cast<lua_CFunction>(operation.nativeFunction));
			lua_setfield(L, -2, operation.getFunction().c_str());
		}

		lua_setfield(L, -2, space.c_str());
	}

	lua_newtable(L);
	lua_pushcfunction(L, reguieditor_index);
	lua_setfield(L, -2, "__index");
	lua_setmetatable(L, -2);

	lua_pop(L, 1);
}
