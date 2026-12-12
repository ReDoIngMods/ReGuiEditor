#include "WrapUuid.hpp"


#include <Base/Uuid/Uuid.hpp>

#include <Scripting/LuaRuntime.hpp>
#include <Scripting/LuaUserdata.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

int scripting::WrapUuid::uuid_new(lua_State* L) {
	if (lua_gettop(L) == 0) {
		LuaUserdata::create<base::Uuid>(L, base::Uuid::generateRandom());
		return 1;
	}

	if (LuaUserdata::test<base::Uuid>(L, 1)) {
		LuaUserdata::create<base::Uuid>(L, LuaUserdata::check<base::Uuid>(L, 1));
		return 1;
	}

	size_t length = 0;
	const char* text = luaL_checklstring(L, 1, &length);

	const std::optional<base::Uuid> uuid = base::Uuid::fromString(std::string_view(text, length));
	if (!uuid)
		return luaL_error(L, "invalid uuid '%s'", text);

	LuaUserdata::create<base::Uuid>(L, *uuid);
	return 1;
}

int scripting::WrapUuid::uuid_getNil(lua_State* L) {
	LuaUserdata::create<base::Uuid>(L);
	return 1;
}

int scripting::WrapUuid::uuid_generateRandom(lua_State* L) {
	LuaUserdata::create<base::Uuid>(L, base::Uuid::generateRandom());
	return 1;
}

int scripting::WrapUuid::uuid_generateNamed(lua_State* L) {
	size_t length = 0;
	const char* name = luaL_checklstring(L, 2, &length);

	const base::Uuid uuidNamespace = LuaUserdata::check<base::Uuid>(L, 1);
	LuaUserdata::create<base::Uuid>(L, base::Uuid::generateNamed(uuidNamespace, std::string_view(name, length)));
	return 1;
}

int scripting::WrapUuid::uuid_isNil(lua_State* L) {
	lua_pushboolean(L, LuaUserdata::check<base::Uuid>(L, 1).isNil());
	return 1;
}

int scripting::WrapUuid::uuid_eq(lua_State* L) {
	lua_pushboolean(L, LuaUserdata::check<base::Uuid>(L, 1) == LuaUserdata::check<base::Uuid>(L, 2));
	return 1;
}

int scripting::WrapUuid::uuid_tostring(lua_State* L) {
	const std::string text = LuaUserdata::check<base::Uuid>(L, 1).toString();
	lua_pushlstring(L, text.data(), text.size());
	return 1;
}

void scripting::WrapUuid::wrap(lua_State* L, UserdataRegistry& registry) {
	static const luaL_Reg constructors[] = {
		{ "new", uuid_new },
		{ "getNil", uuid_getNil },
		{ "generateRandom", uuid_generateRandom },
		{ "generateNamed", uuid_generateNamed },

		{ nullptr, nullptr }
	};

	UserdataDefinition* definition = registry.createDefinition("Uuid", 1003);
	definition->bind<base::Uuid>();

	definition->addMethod("isNil", uuid_isNil);

	definition->addMetamethod("__eq", uuid_eq);
	definition->addMetamethod("__tostring", uuid_tostring);

	lua_newtable(L);
	luaL_register(L, nullptr, constructors);
	lua_setfield(L, -2, "uuid");
}

