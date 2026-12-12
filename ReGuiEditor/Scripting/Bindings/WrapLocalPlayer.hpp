#pragma once
#include <LuaJIT/lua.h>

namespace scripting {
	// `sm.localPlayer`: the player the GUI is for. The editor has no world, so only what a GUI shows is there.
	class WrapLocalPlayer final {
		static int localPlayer_getHotbar(lua_State* L);
		static int localPlayer_getInventory(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
