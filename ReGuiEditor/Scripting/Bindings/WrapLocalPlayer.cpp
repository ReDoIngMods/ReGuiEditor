#include "WrapLocalPlayer.hpp"

#include "WrapContainer.hpp"

#include <GameGui/Containers/ContainerRegistry.hpp>
#include <GameGui/GameGui.hpp>
#include <Scripting/LuaUtil.hpp>

#include <LuaJIT/lauxlib.h>

int scripting::WrapLocalPlayer::localPlayer_getHotbar(lua_State* L) {
	if (lua_gettop(L) != 0)
		return luaL_error(L, "sm.localPlayer.getHotbar expects no arguments");

	WrapContainer::pushContainer(L, getEnvironment(L).gameGui.getContainers().getHotbar());
	return 1;
}

int scripting::WrapLocalPlayer::localPlayer_getInventory(lua_State* L) {
	if (lua_gettop(L) != 0)
		return luaL_error(L, "sm.localPlayer.getInventory expects no arguments");

	WrapContainer::pushContainer(L, getEnvironment(L).gameGui.getContainers().getInventory());
	return 1;
}

void scripting::WrapLocalPlayer::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "getHotbar", localPlayer_getHotbar },
		{ "getInventory", localPlayer_getInventory },
		{ nullptr, nullptr }
	};

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	lua_setfield(L, -2, "localPlayer");
}
