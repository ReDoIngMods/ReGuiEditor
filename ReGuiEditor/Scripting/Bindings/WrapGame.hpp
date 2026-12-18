#pragma once
#include <LuaJIT/lua.h>

namespace scripting {
	// `sm.game`
	class WrapGame final {
		static int game_getActiveModUuids(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
