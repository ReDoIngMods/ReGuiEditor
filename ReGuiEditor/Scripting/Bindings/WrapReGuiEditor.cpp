#include "WrapReGuiEditor.hpp"

#include <Platform/FileSystem/FileSystem.hpp>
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

void scripting::WrapReGuiEditor::wrap(lua_State* L) {
	lua_getglobal(L, "reguieditor");

	lua_newtable(L);
	lua_pushcfunction(L, xml_parse);
	lua_setfield(L, -2, "parse");
	lua_setfield(L, -2, "xml");

	lua_newtable(L);
	lua_pushcfunction(L, fs_exists);
	lua_setfield(L, -2, "exists");
	lua_pushcfunction(L, fs_readText);
	lua_setfield(L, -2, "readText");
	lua_pushcfunction(L, fs_writeText);
	lua_setfield(L, -2, "writeText");
	lua_setfield(L, -2, "fs");

	lua_pop(L, 1);
}
