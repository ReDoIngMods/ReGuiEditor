#pragma once
#include <LuaJIT/lua.h>

namespace scripting {
	// `sm.audio`: the sounds of the game's effects.
	class WrapAudio final {
		static int audio_play(lua_State* L);
		static int audio_getGlobalParameter(lua_State* L);
		static int audio_setGlobalParameter(lua_State* L);
		static int audio_index(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
