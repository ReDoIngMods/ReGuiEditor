#include "WrapLog.hpp"

#include <Base/Log/Logger.hpp>

#include <Scripting/LuaUtil.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

int scripting::WrapLog::sm_log_info(lua_State* L) {
	LOG_INFO(CATEGORY_LUA, "{}", LuaUtils::argsToString(L));
	return 0;
}

int scripting::WrapLog::sm_log_warning(lua_State* L) {
	LOG_WARNING(CATEGORY_LUA, "{}", LuaUtils::argsToString(L));
	return 0;
}

int scripting::WrapLog::sm_log_error(lua_State* L) {
	LOG_ERROR(CATEGORY_LUA, "{}", LuaUtils::argsToString(L));
	return 0;
}

void scripting::WrapLog::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "info",    sm_log_info },
		{ "warning", sm_log_warning },
		{ "error",   sm_log_error },

		{ nullptr, nullptr }
	};

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	lua_setfield(L, -2, "log");
}

