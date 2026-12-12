#pragma once

#include <LuaJIT/lua.h>

namespace scripting {
	class WrapLog final {
		static int sm_log_info(lua_State* L);
		static int sm_log_warning(lua_State* L);
		static int sm_log_error(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
