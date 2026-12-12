#pragma once

#include <LuaJIT/lua.h>

namespace scripting {
	class WrapGui final {
		static int sm_gui_getScreenSize(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
