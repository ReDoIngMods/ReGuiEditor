#pragma once
#include "../LuaUserdata.hpp"

#include <LuaJIT/lua.h>

#include <memory>
#include <string>

namespace gamegui {
	class JsonGuiInstance;
}

namespace scripting {
	// `Effect`: the handle of an effect of an EffectBox.
	class WrapEffect final {
		static int effect_start(lua_State* L);
		static int effect_stop(lua_State* L);
		static int effect_stopImmediate(lua_State* L);
		static int effect_destroy(lua_State* L);
		static int effect_isPlaying(lua_State* L);
		static int effect_isDone(lua_State* L);
		static int effect_exists(lua_State* L);
		static int effect_setParameter(lua_State* L);
		static int effect_setOffsetPosition(lua_State* L);
	public:
		// Pushes the handle of the effect `effectName` of the EffectBox `widget` of the gui.
		static void push(lua_State* L, std::shared_ptr<gamegui::JsonGuiInstance> gui, std::string widget, std::string effectName);

		static void wrap(UserdataRegistry& registry);

		// Adds `sm.effect` to the table on top of the stack: `createEffect2D`, for the sound of an effect.
		static void wrapNamespace(lua_State* L);
	};
}
