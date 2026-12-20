#include "WrapSm.hpp"

#include "WrapAudio.hpp"
#include "WrapColor.hpp"
#include "WrapContainer.hpp"
#include "WrapEffect.hpp"
#include "WrapGame.hpp"
#include "WrapGui.hpp"
#include "WrapJson.hpp"
#include "WrapJsonGui.hpp"
#include "WrapLocalPlayer.hpp"
#include "WrapLog.hpp"
#include "WrapNoise.hpp"
#include "WrapQuat.hpp"
#include "WrapUtil.hpp"
#include "WrapUuid.hpp"
#include "WrapVec3.hpp"

#include <Scripting/LuaRuntime.hpp>
#include <Scripting/LuaUtil.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>
#include <array>
#include <utility>

int scripting::WrapSm::sm_exists(lua_State* L) {
	if (lua_gettop(L) != 1)
		return luaL_error(L, "sm.exists expects exactly one argument");

	lua_pushboolean(L, !lua_isnil(L, 1));
	return 1;
}

int scripting::WrapSm::sm_isServerMode(lua_State* L) {
	lua_pushboolean(L, false);
	return 1;
}

void scripting::WrapSm::wrap(lua_State* L) {
	lua_newtable(L);

	lua_pushstring(L, "1.0.6.889");
	lua_setfield(L, -2, "version");

	static const luaL_Reg functions[] = {
		{ "exists", sm_exists },
		{ "isServerMode", sm_isServerMode },
		{ nullptr, nullptr }
	};

	luaL_register(L, nullptr, functions);

	static constexpr auto types = std::to_array<std::pair<const char*, int>>({
		{ "nil",           LUA_TNIL },
		{ "boolean",       LUA_TBOOLEAN },
		{ "lightuserdata", LUA_TLIGHTUSERDATA },
		{ "number",        LUA_TNUMBER },
		{ "string",        LUA_TSTRING },
		{ "table",         LUA_TTABLE },
		{ "function",      LUA_TFUNCTION },
		{ "userdata",      LUA_TUSERDATA },
		{ "thread",        LUA_TTHREAD }
	});

	lua_newtable(L);
	for (const auto& [typeName, typeValue] : types) {
		lua_pushinteger(L, typeValue);
		lua_setfield(L, -2, typeName);

		lua_pushstring(L, typeName);
		lua_pushfstring(L, "%d", typeValue);
		lua_settable(L, -3);
	}

	lua_setfield(L, -2, "types");

	UserdataRegistry& registry = getEnvironment(L).runtime.getUserdataRegistry();

	WrapAudio::wrap(L);
	WrapColor::wrap(L, registry);
	WrapContainer::wrap(L);
	WrapEffect::wrap(registry);
	WrapEffect::wrapNamespace(L);
	WrapGame::wrap(L);
	WrapGui::wrap(L);
	WrapJson::wrap(L);
	WrapJsonGui::wrap(L);
	WrapLocalPlayer::wrap(L);
	WrapLog::wrap(L);
	WrapNoise::wrap(L);
	WrapQuat::wrap(L, registry);
	WrapUtil::wrap(L);
	WrapUuid::wrap(L, registry);
	WrapVec3::wrap(L, registry);

	lua_setglobal(L, "sm");
}

