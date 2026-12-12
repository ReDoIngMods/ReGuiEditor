#include "WrapGui.hpp"

#include <GameGui/GameGui.hpp>
#include <Scripting/LuaUtil.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

int scripting::WrapGui::sm_gui_getScreenSize(lua_State* L) {
	const gamegui::GameGui& gameGui = getEnvironment(L).gameGui;

	lua_pushnumber(L, gameGui.getRenderTargetWidth());
	lua_pushnumber(L, gameGui.getRenderTargetHeight());
	return 2;
}


void scripting::WrapGui::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "getScreenSize", sm_gui_getScreenSize },

		{ nullptr, nullptr }
	};

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	lua_setfield(L, -2, "gui");
}

