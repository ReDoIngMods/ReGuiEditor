#pragma once
#include "../LuaUserdata.hpp"

#include <LuaJIT/lua.h>

namespace scripting {
	class WrapUuid final {
		static int uuid_new(lua_State* L);
		static int uuid_getNil(lua_State* L);
		static int uuid_generateRandom(lua_State* L);
		static int uuid_generateNamed(lua_State* L);
		static int uuid_isNil(lua_State* L);
		static int uuid_eq(lua_State* L);
		static int uuid_tostring(lua_State* L);
	public:
		static void wrap(lua_State* L, UserdataRegistry& registry);
	};
}
