#pragma once

#include <LuaJIT/lua.h>

namespace scripting {
	class WrapGlobal final {
		static int global_dofile(lua_State* L);
		static int global_enumType(lua_State* L);
		static int global_print(lua_State* L);
		static int global_type(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
