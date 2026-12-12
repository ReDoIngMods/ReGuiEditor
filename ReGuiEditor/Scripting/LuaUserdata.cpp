#include "LuaUserdata.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <algorithm>
#include <memory>
#include <string>


template <typename Entries>
static void pushTable(lua_State* L, const Entries& entries) {
	lua_createtable(L, 0, static_cast<int>(entries.size()));

	for (const auto& entry : entries) {
		lua_pushcfunction(L, entry.function);
		lua_setfield(L, -2, entry.name.c_str());
	}
}

int scripting::UserdataRegistry::indexDispatch(lua_State* L) {
	if (lua_type(L, 2) == LUA_TSTRING) {
		lua_pushvalue(L, 2);
		lua_rawget(L, lua_upvalueindex(1));

		if (!lua_isnil(L, -1)) {
			lua_pushvalue(L, 1);
			lua_call(L, 1, 1);
			return 1;
		}

		lua_pushvalue(L, 2);
		lua_rawget(L, lua_upvalueindex(2));
		if (!lua_isnil(L, -1))
			return 1;
	}

	lua_pushnil(L);
	return 1;
}

int scripting::UserdataRegistry::newIndexDispatch(lua_State* L) {
	if (lua_type(L, 2) == LUA_TSTRING) {
		lua_pushvalue(L, 2);
		lua_rawget(L, lua_upvalueindex(1));

		if (!lua_isnil(L, -1)) {
			lua_pushvalue(L, 1);
			lua_pushvalue(L, 3);
			lua_call(L, 2, 0);
			return 0;
		}
	}

	return luaL_error(L, "cannot set '%s' on %s", lua_tostring(L, 2), lua_tostring(L, lua_upvalueindex(2)));
}

scripting::UserdataDefinition* scripting::UserdataRegistry::createDefinition(const std::string& name, int typeId) {
	const bool exists = std::any_of(this->definitions_.begin(), this->definitions_.end(), [&name](const std::unique_ptr<UserdataDefinition>& definition) -> bool {
		return definition->getName() == name;
	});

	if (exists) {
		LOG_ERROR(CATEGORY_LUA, "Userdata definition '{}' already exists.", name);
		return nullptr;
	}

	this->definitions_.push_back(std::make_unique<UserdataDefinition>(name, typeId));
	return this->definitions_.back().get();
}

void scripting::UserdataRegistry::registerAll(lua_State* L) {
	if (this->isRegistered_)
		return;

	for (const std::unique_ptr<UserdataDefinition>& definition : this->definitions_)
		registerMetatable(L, *definition);

	this->isRegistered_ = true;
}

void scripting::UserdataRegistry::registerMetatable(lua_State* L, const UserdataDefinition& definition) {
	luaL_newmetatable(L, definition.name_.c_str());

	for (const UserdataDefinition::Entry& metamethod : definition.metamethods_) {
		lua_pushcfunction(L, metamethod.function);
		lua_setfield(L, -2, metamethod.name.c_str());
	}

	lua_pushstring(L, definition.name_.c_str());
	lua_setfield(L, -2, "__name");

	lua_pushinteger(L, definition.typeId_);
	lua_setfield(L, -2, "__typeid");

	pushTable(L, definition.getters_);
	pushTable(L, definition.methods_);
	lua_pushcclosure(L, &UserdataRegistry::indexDispatch, 2);
	lua_setfield(L, -2, "__index");

	pushTable(L, definition.setters_);
	lua_pushstring(L, definition.name_.c_str());
	lua_pushcclosure(L, &UserdataRegistry::newIndexDispatch, 2);
	lua_setfield(L, -2, "__newindex");

	if (definition.destructor_) {
		lua_pushcfunction(L, definition.destructor_);
		lua_setfield(L, -2, "__gc");
	}

	lua_pop(L, 1);

	lua_getglobal(L, "sm");
	lua_getfield(L, -1, "types");
	lua_pushinteger(L, definition.typeId_);
	lua_pushstring(L, definition.name_.c_str());
	lua_settable(L, -3);
	lua_pop(L, 2);
}
