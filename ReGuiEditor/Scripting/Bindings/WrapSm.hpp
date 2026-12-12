#pragma once

#include <LuaJIT/lua.h>

namespace scripting {
	class WrapSm final {
		static int sm_exists(lua_State* L);
		static int sm_isServerMode(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
