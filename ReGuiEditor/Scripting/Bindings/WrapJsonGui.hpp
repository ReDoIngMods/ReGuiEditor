#pragma once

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
	class JsonGuiInstance;
}

namespace scripting {
	class WrapJsonGui final {
		static void readBool(lua_State* L, int table, const char* key, bool& value);
		static void readNumber(lua_State* L, int table, const char* key, float& value);
		static void readString(lua_State* L, int table, const char* key, std::string& value);
		static gamegui::JsonGuiInstance& checkGui(lua_State* L, int index);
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
		static int jsonWidget_startEffect(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
