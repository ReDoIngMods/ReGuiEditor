#include "WrapAudio.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Math/Vector3.hpp>

#include <Effects/EffectSystem.hpp>
#include <GameGui/GameGui.hpp>
#include <Platform/Audio/AudioEngine.hpp>
#include <Scripting/LuaUserdata.hpp>
#include <Scripting/LuaUtil.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <string>
#include <string_view>
#include <vector>

// A script asked for the sound, so it plays even when no Test Mode is open. The editor has no world: the position is checked and not used.
int scripting::WrapAudio::audio_play(lua_State* L) {
	const char* name = luaL_checkstring(L, 1);
	if (!lua_isnoneornil(L, 2))
		static_cast<void>(LuaUserdata::check<base::Vector3>(L, 2));

	if (!getEnvironment(L).gameGui.getEffects().playSound(name, true))
		LOG_WARNING(CATEGORY_LUA, "sm.audio.play: could not play '{}' (there is no such sound, or sound is off).", name);

	return 0;
}

int scripting::WrapAudio::audio_getGlobalParameter(lua_State* L) {
	lua_pushnumber(L, getEnvironment(L).gameGui.getAudio().getGlobalParameter(luaL_checkstring(L, 1)));
	return 1;
}

int scripting::WrapAudio::audio_setGlobalParameter(lua_State* L) {
	const char* name = luaL_checkstring(L, 1);
	const double value = luaL_checknumber(L, 2);

	getEnvironment(L).gameGui.getAudio().setGlobalParameter(name, static_cast<float>(value));
	return 0;
}

// `soundList` is made on first use: reading the effect sets takes a moment.
int scripting::WrapAudio::audio_index(lua_State* L) {
	const char* key = lua_tostring(L, 2);
	if (!key || std::string_view(key) != "soundList")
		return 0;

	const std::vector<std::string> names = getEnvironment(L).gameGui.getEffects().getSoundNames();

	lua_createtable(L, static_cast<int>(names.size()), 0);
	int position = 1;
	for (const std::string& name : names) {
		lua_pushlstring(L, name.data(), name.size());
		lua_rawseti(L, -2, position++);
	}

	lua_pushstring(L, "soundList");
	lua_pushvalue(L, -2);
	lua_rawset(L, 1);
	return 1;
}

void scripting::WrapAudio::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "play",               audio_play },
		{ "getGlobalParameter", audio_getGlobalParameter },
		{ "setGlobalParameter", audio_setGlobalParameter },

		{ nullptr, nullptr }
	};

	lua_newtable(L);
	luaL_register(L, nullptr, functions);

	lua_newtable(L);
	lua_pushcfunction(L, audio_index);
	lua_setfield(L, -2, "__index");
	lua_setmetatable(L, -2);

	lua_setfield(L, -2, "audio");
}
