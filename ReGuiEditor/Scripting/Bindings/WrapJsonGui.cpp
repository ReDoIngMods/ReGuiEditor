#include "WrapJsonGui.hpp"

#include "WrapJson.hpp"


#include <Base/Uuid/Uuid.hpp>

#include <GameGui/GameGui.hpp>
#include <GameGui/JsonGui/JsonGuiInstance.hpp>
#include <GameGui/JsonGui/JsonGuiTypes.hpp>
#include <Scripting/LuaRuntime.hpp>
#include <Scripting/LuaUserdata.hpp>
#include <Scripting/LuaUtil.hpp>

#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <Base/Json/JSONValue.hpp>

#include <Scripting/LuaVm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct JsonGuiHandle {
	std::shared_ptr<gamegui::JsonGuiInstance> gui;
};

struct JsonWidgetHandle {
	std::shared_ptr<gamegui::JsonGuiInstance> gui;
	std::string name;
};

void scripting::WrapJsonGui::readBool(lua_State* L, int table, const char* key, bool& value) {
	lua_getfield(L, table, key);
	if (!lua_isnil(L, -1))
		value = lua_toboolean(L, -1) != 0;

	lua_pop(L, 1);
}

void scripting::WrapJsonGui::readNumber(lua_State* L, int table, const char* key, float& value) {
	lua_getfield(L, table, key);
	if (lua_isnumber(L, -1))
		value = static_cast<float>(lua_tonumber(L, -1));

	lua_pop(L, 1);
}

void scripting::WrapJsonGui::readString(lua_State* L, int table, const char* key, std::string& value) {
	lua_getfield(L, table, key);
	if (lua_type(L, -1) == LUA_TSTRING) {
		size_t length = 0;
		const char* text = lua_tolstring(L, -1, &length);
		value.assign(text, length);
	}

	lua_pop(L, 1);
}

gamegui::JsonGuiInstance& scripting::WrapJsonGui::checkGui(lua_State* L, int index) {
	return *LuaUserdata::check<JsonGuiHandle>(L, index).gui;
}

void scripting::WrapJsonGui::dispatchGuiEvent(LuaRuntime& lua, const base::Uuid& modLocalId, const gamegui::GuiEvent& event) {
	LuaVm* vm = lua.getVM(modLocalId);
	if (!vm || !vm->isInitialized())
		return;

	lua_State* L = vm->getState();
	if (!lua_checkstack(L, 4))
		return;

	lua_pushlstring(L, event.widget.data(), event.widget.size());
	int argCount = 1;

	switch (event.type) {
	case gamegui::GuiEventType::TextEdit:
	case gamegui::GuiEventType::TextEnter:
		lua_pushlstring(L, event.text.data(), event.text.size());
		argCount = 2;
		break;
	case gamegui::GuiEventType::Drag:
		lua_pushinteger(L, event.x);
		lua_pushinteger(L, event.y);
		argCount = 3;
		break;
	case gamegui::GuiEventType::MouseWheel:
		lua_pushinteger(L, event.x);
		argCount = 2;
		break;
	default:
		break;
	}

	(void)vm->callFunction(event.handler, argCount, 0);
}

int scripting::WrapJsonGui::jsonGui_createGui(lua_State* L) {
	const ScriptEnvironment& environment = getEnvironment(L);

	gamegui::GuiSettings settings;
	if (!lua_isnoneornil(L, 1)) {
		luaL_checktype(L, 1, LUA_TTABLE);

		readBool(L, 1, "isHud", settings.isHud);
		readBool(L, 1, "isInteractive", settings.isInteractive);
		readBool(L, 1, "needsCursor", settings.needsCursor);
		readBool(L, 1, "hidesHotbar", settings.hidesHotbar);
		readBool(L, 1, "isOverlapped", settings.isOverlapped);
		readBool(L, 1, "openCloseAudio", settings.openCloseAudio);

		readNumber(L, 1, "backgroundAlpha", settings.backgroundAlpha);

		readString(L, 1, "handleKeySetup", settings.handleKeySetup);
		readString(L, 1, "name", settings.name);
		readString(L, 1, "layer", settings.layer);
	}

	LuaRuntime* luaRuntime = &environment.runtime;

	const LuaVm* creator = LuaUtils::getLuaVM(L);
	if (!creator)
		creator = luaRuntime->getReGuiVM();

	std::shared_ptr<gamegui::JsonGuiInstance> gui = environment.gameGui.createJsonGuiInstance(std::move(settings));
	if (creator) {
		gui->setEventSink([luaRuntime, modLocalId = creator->getModLocalId()](const gamegui::GuiEvent& event) -> void {
			dispatchGuiEvent(*luaRuntime, modLocalId, event);
		});
	}

	JsonGuiHandle handle;
	handle.gui = std::move(gui);

	LuaUserdata::create<JsonGuiHandle>(L, std::move(handle));
	return 1;
}

int scripting::WrapJsonGui::jsonGui_getViewSize(lua_State* L) {
	const gamegui::GameGui& guiService = getEnvironment(L).gameGui;

	const uint32_t width = guiService.getRenderTargetWidth();
	const uint32_t height = guiService.getRenderTargetHeight();
	if (width == 0 || height == 0) {
		lua_pushinteger(L, 0);
		lua_pushinteger(L, 0);
		return 2;
	}

	const double scale = static_cast<double>(width) / static_cast<double>(height) / (16.0 / 9.0);

	lua_pushinteger(L, static_cast<lua_Integer>(std::llround(720 * std::max(scale, 1.0))));
	lua_pushinteger(L, static_cast<lua_Integer>(std::llround(720 * std::max(1.0 / scale, 1.0))));
	return 2;
}

int scripting::WrapJsonGui::jsonGui_render(lua_State* L) {
	gamegui::JsonGuiInstance& gui = checkGui(L, 1);
	luaL_checktype(L, 2, LUA_TTABLE);

	base::JSONValue document;
	std::string error;
	if (!WrapJson::toJson(L, 2, document, error))
		return luaL_error(L, "failed to convert table to JSON: %s", error.c_str());

	(void)gui.render(document);
	return 0;
}

int scripting::WrapJsonGui::jsonGui_isActive(lua_State* L) {
	lua_pushboolean(L, checkGui(L, 1).isActive());
	return 1;
}

int scripting::WrapJsonGui::jsonGui_close(lua_State* L) {
	checkGui(L, 1).close();
	return 0;
}

int scripting::WrapJsonGui::jsonGui_setHidden(lua_State* L) {
	gamegui::JsonGuiInstance& gui = checkGui(L, 1);
	luaL_checktype(L, 2, LUA_TBOOLEAN);

	gui.setHidden(lua_toboolean(L, 2) != 0);
	return 0;
}

int scripting::WrapJsonGui::jsonGui_isHidden(lua_State* L) {
	lua_pushboolean(L, checkGui(L, 1).isHidden());
	return 1;
}

int scripting::WrapJsonGui::jsonGui_clearOnCloseCallback(lua_State* L) {
	checkGui(L, 1).clearOnCloseCallback();
	return 0;
}

int scripting::WrapJsonGui::jsonGui_getWidgetAbsolutePosition(lua_State* L) {
	const gamegui::JsonGuiInstance& gui = checkGui(L, 1);

	const MyGUI::Widget* widget = gui.findWidget(luaL_checkstring(L, 2));
	if (!widget) {
		lua_pushnil(L);
		return 1;
	}

	const MyGUI::IntPoint& position = widget->getAbsolutePosition();
	lua_pushinteger(L, position.left);
	lua_pushinteger(L, position.top);
	return 2;
}

// Editor extension, not part of the game's API: the rectangle a widget really got, in render target pixels.
// `names` leads from the root to the widget, see JsonGuiInstance::findWidgetByPath. Returns x, y, width, height, or nil.
int scripting::WrapJsonGui::jsonGui_getWidgetBounds(lua_State* L) {
	const gamegui::JsonGuiInstance& gui = checkGui(L, 1);
	luaL_checktype(L, 2, LUA_TTABLE);

	std::vector<std::string> names;
	const int count = static_cast<int>(lua_objlen(L, 2));
	for (int index = 1; index <= count; ++index) {
		lua_rawgeti(L, 2, index);
		if (lua_type(L, -1) == LUA_TSTRING)
			names.emplace_back(lua_tostring(L, -1), lua_objlen(L, -1));

		lua_pop(L, 1);
	}

	const MyGUI::Widget* widget = gui.findWidgetByPath(names);
	if (!widget) {
		lua_pushnil(L);
		return 1;
	}

	const MyGUI::IntCoord coord = widget->getAbsoluteCoord();
	lua_pushinteger(L, coord.left);
	lua_pushinteger(L, coord.top);
	lua_pushinteger(L, coord.width);
	lua_pushinteger(L, coord.height);
	return 4;
}

// Editor extension, not part of the game's API: the names from the root to the topmost widget at a point of the render target, or nil.
int scripting::WrapJsonGui::jsonGui_getWidgetPathAt(lua_State* L) {
	const gamegui::JsonGuiInstance& gui = checkGui(L, 1);
	const MyGUI::IntPoint point(static_cast<int>(std::floor(luaL_checknumber(L, 2))), static_cast<int>(std::floor(luaL_checknumber(L, 3))));

	const std::vector<std::string> path = gui.findPathAt(point);
	if (path.empty()) {
		lua_pushnil(L);
		return 1;
	}

	lua_createtable(L, static_cast<int>(path.size()), 0);
	for (size_t index = 0; index < path.size(); ++index) {
		lua_pushlstring(L, path[index].data(), path[index].size());
		lua_rawseti(L, -2, static_cast<int>(index + 1));
	}

	return 1;
}

int scripting::WrapJsonGui::jsonGui_getWidget(lua_State* L) {
	const JsonGuiHandle& handle = LuaUserdata::check<JsonGuiHandle>(L, 1);
	const char* name = luaL_checkstring(L, 2);

	if (!handle.gui->findWidget(name)) {
		lua_pushnil(L);
		return 1;
	}

	JsonWidgetHandle widgetHandle;
	widgetHandle.gui = handle.gui;
	widgetHandle.name = name;

	LuaUserdata::create<JsonWidgetHandle>(L, std::move(widgetHandle));
	return 1;
}

int scripting::WrapJsonGui::jsonWidget_startEffect(lua_State* L) {
	const JsonWidgetHandle& handle = LuaUserdata::check<JsonWidgetHandle>(L, 1);
	const char* effect = luaL_checkstring(L, 2);

	MyGUI::Widget* widget = handle.gui->findWidget(handle.name);
	if (!widget)
		return luaL_error(L, "widget '%s' no longer exists", handle.name.c_str());

	widget->setProperty("EffectName", effect);
	widget->setProperty("PlayState", "Play");
	return 0;
}

void scripting::WrapJsonGui::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "createGui", jsonGui_createGui },
		{ "getViewSize", jsonGui_getViewSize },

		{ nullptr, nullptr }
	};

	UserdataRegistry& userdata = getEnvironment(L).runtime.getUserdataRegistry();

	UserdataDefinition* guiDefinition = userdata.createDefinition("JsonGui", 1018);
	guiDefinition->bind<JsonGuiHandle>();

	guiDefinition->addMethod("render", jsonGui_render);
	guiDefinition->addMethod("isActive", jsonGui_isActive);
	guiDefinition->addMethod("close", jsonGui_close);
	guiDefinition->addMethod("setHidden", jsonGui_setHidden);
	guiDefinition->addMethod("isHidden", jsonGui_isHidden);
	guiDefinition->addMethod("clearOnCloseCallback", jsonGui_clearOnCloseCallback);
	guiDefinition->addMethod("getWidgetAbsolutePosition", jsonGui_getWidgetAbsolutePosition);
	guiDefinition->addMethod("getWidget", jsonGui_getWidget);
	guiDefinition->addMethod("getWidgetBounds", jsonGui_getWidgetBounds);
	guiDefinition->addMethod("getWidgetPathAt", jsonGui_getWidgetPathAt);

	UserdataDefinition* widgetDefinition = userdata.createDefinition("JsonWidget", 1019);
	widgetDefinition->bind<JsonWidgetHandle>();

	widgetDefinition->addMethod("startEffect", jsonWidget_startEffect);

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	lua_setfield(L, -2, "jsonGui");
}

