#pragma once

#include <GameGui/JsonGui/JsonGuiTypes.hpp>

#include <string>
#include <LuaJIT/lua.h>

namespace scripting {
	class LuaRuntime;
}

namespace base {
	struct Uuid;
}

namespace gamegui {
	struct GuiEvent;
	struct GuiSettings;
	class JsonGuiInstance;
}

namespace MyGUI {
	class Widget;
}

namespace scripting {
	class WrapJsonGui final {
		// The argument checks of the game's bindings, with its error messages. Counts include `self`.
		static void checkArgCount(lua_State* L, int minimum, int maximum);
		static void checkType(lua_State* L, int index, int type, const char* name);
		static bool optBool(lua_State* L, int index);
		static lua_Integer checkInteger(lua_State* L, int index);

		static gamegui::JsonGuiInstance& checkGui(lua_State* L, int index);
		static MyGUI::Widget& checkWidget(lua_State* L);
		static void dispatchGuiEvent(LuaRuntime& lua, const base::Uuid& modLocalId, const gamegui::GuiEvent& event);

		static int jsonGui_createGui(lua_State* L);
		static int jsonGui_getViewSize(lua_State* L);
		static int jsonGui_render(lua_State* L);
		static int jsonGui_isActive(lua_State* L);
		static int jsonGui_close(lua_State* L);
		static int jsonGui_setHidden(lua_State* L);
		static int jsonGui_isHidden(lua_State* L);
		static int jsonGui_clearOnCloseCallback(lua_State* L);
		static int jsonGui_getWidgetAbsolutePosition(lua_State* L);
		static int jsonGui_getWidgetBounds(lua_State* L);
		static int jsonGui_getWidgetPathAt(lua_State* L);
		static int jsonGui_getWidget(lua_State* L);
		static int jsonGui_getId(lua_State* L);

		static int jsonWidget_setVisible(lua_State* L);
		static int jsonWidget_setPosition(lua_State* L);
		static int jsonWidget_setUserString(lua_State* L);
		static int jsonWidget_getUserString(lua_State* L);
		static int jsonWidget_getName(lua_State* L);
		static int jsonWidget_startEffect(lua_State* L);
		static int jsonWidget_stopEffect(lua_State* L);
		static int jsonWidget_isEffectPlaying(lua_State* L);
		static int jsonWidget_isEffectDone(lua_State* L);
		static int jsonWidget_getEffect(lua_State* L);
		static int jsonWidget_setPreview(lua_State* L);

		// Effect, the handle of an effect of an EffectBox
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
		// Reads the settings table at `index`, as `sm.jsonGui.createGui` and `sm.gui.createGuiFromLayout` take it. Unknown keys are ignored.
		static void readSettings(lua_State* L, int index, gamegui::GuiSettings& settings);

		// Calls the script that is running when a gui reports an event. Empty if there is no script to call.
		[[nodiscard]] static gamegui::GuiEventSink makeEventSink(lua_State* L);

		static void wrap(lua_State* L);
	};
}
