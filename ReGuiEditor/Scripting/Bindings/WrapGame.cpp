#include "WrapGame.hpp"

#include <Base/Uuid/Uuid.hpp>

#include <Scripting/LuaRuntime.hpp>
#include <Scripting/LuaUserdata.hpp>
#include <Scripting/LuaUtil.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <vector>

// The mods that run scripts in the editor: sm.regui and the ReGui addons.
int scripting::WrapGame::game_getActiveModUuids(lua_State* L) {
	const std::vector<base::Uuid> uuids = getEnvironment(L).runtime.getActiveModUuids();

	lua_createtable(L, static_cast<int>(uuids.size()), 0);
	int position = 1;
	for (const base::Uuid& uuid : uuids) {
		LuaUserdata::create<base::Uuid>(L, uuid);
		lua_rawseti(L, -2, position++);
	}

	return 1;
}

void scripting::WrapGame::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "getActiveModUuids", game_getActiveModUuids },

		{ nullptr, nullptr }
	};

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	lua_setfield(L, -2, "game");
}
