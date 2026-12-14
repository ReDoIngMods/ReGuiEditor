#include "WrapJsonGui.hpp"

#include "WrapJson.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Math/Vector3.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <GameGui/GameGui.hpp>
#include <GameGui/JsonGui/Behaviors/EffectBoxBehavior.hpp>
#include <GameGui/JsonGui/Behaviors/PreviewBoxBehavior.hpp>
#include <GameGui/JsonGui/JsonGuiInstance.hpp>
#include <GameGui/JsonGui/JsonGuiParsing.hpp>
#include <GameGui/JsonGui/JsonGuiTypes.hpp>
#include <Scripting/LuaRuntime.hpp>
#include <Scripting/LuaUserdata.hpp>
#include <Scripting/LuaUtil.hpp>
#include <Scripting/LuaVm.hpp>

#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <Base/Json/JSONValue.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct JsonGuiHandle {
	std::shared_ptr<gamegui::JsonGuiInstance> gui;
};

struct EffectHandle {
	std::shared_ptr<gamegui::JsonGuiInstance> gui;
	std::string widget;
	std::string name;
};

struct JsonWidgetHandle {
	std::shared_ptr<gamegui::JsonGuiInstance> gui;
	std::string name;
};

void scripting::WrapJsonGui::checkArgCount(lua_State* L, int minimum, int maximum) {
	const int count = lua_gettop(L);
	if (minimum == maximum && count != minimum)
		luaL_error(L, "Expected %d arguments (got %d)", minimum, count);

	if (count < minimum)
		luaL_error(L, "Expected at least %d arguments (got %d)", minimum, count);

	if (count > maximum)
		luaL_error(L, "Expected at most %d arguments (got %d)", maximum, count);
}

void scripting::WrapJsonGui::checkType(lua_State* L, int index, int type, const char* name) {
	if (lua_type(L, index) != type)
		luaL_argerror(L, index, lua_pushfstring(L, "%s expected, got %s", name, luaL_typename(L, index)));
}

bool scripting::WrapJsonGui::optBool(lua_State* L, int index) {
	if (lua_isnoneornil(L, index))
		return false;

	checkType(L, index, LUA_TBOOLEAN, "boolean");
	return lua_toboolean(L, index) != 0;
}

lua_Integer scripting::WrapJsonGui::checkInteger(lua_State* L, int index) {
	checkType(L, index, LUA_TNUMBER, "integer");

	const lua_Number number = lua_tonumber(L, index);
	if (number != std::floor(number))
		luaL_argerror(L, index, "integer expected, got number");

	return static_cast<lua_Integer>(number);
}

gamegui::JsonGuiInstance& scripting::WrapJsonGui::checkGui(lua_State* L, int index) {
	return *LuaUserdata::check<JsonGuiHandle>(L, index).gui;
}

MyGUI::Widget& scripting::WrapJsonGui::checkWidget(lua_State* L) {
	const JsonWidgetHandle& handle = LuaUserdata::check<JsonWidgetHandle>(L, 1);

	MyGUI::Widget* widget = handle.gui->findWidget(handle.name);
	if (!widget)
		luaL_error(L, "JsonWidget does not exist");

	return *widget;
}

void scripting::WrapJsonGui::dispatchGuiEvent(LuaRuntime& lua, const base::Uuid& modLocalId, const gamegui::GuiEvent& event) {
	LuaVm* vm = lua.getVM(modLocalId);
	if (!vm || !vm->isInitialized())
		return;

	lua_State* L = vm->getState();
	if (!lua_checkstack(L, 6))
		return;

	int argCount = 0;
	switch (event.type) {
	case gamegui::GuiEventType::Click:
		lua_pushlstring(L, event.widget.data(), event.widget.size());
		argCount = 1;
		if (!event.data.isType(base::JSONType::None)) {
			WrapJson::pushJson(L, event.data);
			argCount = 2;
		}

		break;
	case gamegui::GuiEventType::TextEdit:
	case gamegui::GuiEventType::TextEnter:
		lua_pushlstring(L, event.widget.data(), event.widget.size());
		lua_pushlstring(L, event.text.data(), event.text.size());
		argCount = 2;
		break;
	case gamegui::GuiEventType::Pressed:
	case gamegui::GuiEventType::Released:
	case gamegui::GuiEventType::Drag:
		lua_pushlstring(L, event.widget.data(), event.widget.size());
		lua_pushinteger(L, event.x);
		lua_pushinteger(L, event.y);
		argCount = 3;
		break;
	case gamegui::GuiEventType::MouseWheel:
		lua_pushlstring(L, event.widget.data(), event.widget.size());
		lua_pushinteger(L, event.x);
		argCount = 2;
		break;
	case gamegui::GuiEventType::SliderChanged:
	case gamegui::GuiEventType::SliderReleased:
		lua_pushlstring(L, event.widget.data(), event.widget.size());
		lua_pushnumber(L, event.value);
		argCount = 2;
		break;
	case gamegui::GuiEventType::ItemEndDrag:
		// The game does not say what this callback gets; it is told the box and the slot the item left.
		lua_pushlstring(L, event.widget.data(), event.widget.size());
		lua_pushinteger(L, event.containerId);
		lua_pushinteger(L, event.slot);
		argCount = 3;
		break;
	case gamegui::GuiEventType::GridButton:
	case gamegui::GuiEventType::GridItemClicked:
		// The button or the grid, the index of the item, and the item as the script gave it.
		lua_pushlstring(L, event.widget.data(), event.widget.size());
		lua_pushinteger(L, event.slot);
		WrapJson::pushJson(L, event.data);
		argCount = 3;
		break;
	case gamegui::GuiEventType::DropDownChanged:
		// The option the user picked, as the script gave it.
		lua_pushlstring(L, event.text.data(), event.text.size());
		argCount = 1;
		break;
	default:
		// onOpen and onClose are called with the script alone.
		break;
	}

	(void)vm->callFunction(event.handler, argCount, 0);
}

void scripting::WrapJsonGui::readSettings(lua_State* L, int index, gamegui::GuiSettings& settings) {
	checkType(L, index, LUA_TTABLE, "table");

	// Unknown keys are ignored; a key that is not a string is an error.
	lua_pushnil(L);
	while (lua_next(L, index) != 0) {
		if (lua_type(L, -2) != LUA_TSTRING)
			luaL_argerror(L, index, lua_pushfstring(L, "string expected, got %s", luaL_typename(L, -2)));

		const std::string key = lua_tostring(L, -2);

		// The value is on the stack top; the error blames the settings table, which is the argument.
		const auto expect = [&](int type, const char* name) -> void {
			if (lua_type(L, -1) != type)
				luaL_argerror(L, index, lua_pushfstring(L, "%s expected, got %s", name, luaL_typename(L, -1)));
		};

		const auto boolean = [&](bool& value) -> void {
			if (!lua_isnil(L, -1))
				expect(LUA_TBOOLEAN, "boolean");

			value = lua_toboolean(L, -1) != 0;
		};

		const auto string = [&](std::string& value) -> void {
			expect(LUA_TSTRING, "string");

			size_t length = 0;
			const char* text = lua_tolstring(L, -1, &length);
			value.assign(text, length);
		};

		if (key == "isHud") boolean(settings.isHud);
		else if (key == "needsCursor") boolean(settings.needsCursor);
		else if (key == "isInteractive") boolean(settings.isInteractive);
		else if (key == "hidesHotbar") boolean(settings.hidesHotbar);
		else if (key == "isOverlapped") boolean(settings.isOverlapped);
		else if (key == "openCloseAudio") boolean(settings.openCloseAudio);
		else if (key == "backgroundAlpha") {
			if (lua_type(L, -1) != LUA_TNUMBER || !std::isfinite(lua_tonumber(L, -1)))
				luaL_error(L, "finite number expected, got %s", luaL_typename(L, -1));

			settings.backgroundAlpha = static_cast<float>(lua_tonumber(L, -1));
		} else if (key == "handleKeySetup") string(settings.handleKeySetup);
		else if (key == "name") string(settings.name);
		else if (key == "layer") string(settings.layer);

		lua_pop(L, 1);
	}
}

gamegui::GuiEventSink scripting::WrapJsonGui::makeEventSink(lua_State* L) {
	LuaRuntime* luaRuntime = &getEnvironment(L).runtime;

	const LuaVm* creator = LuaUtils::getLuaVM(L);
	if (!creator)
		creator = luaRuntime->getReGuiVM();

	if (!creator)
		return {};

	return [luaRuntime, modLocalId = creator->getModLocalId()](const gamegui::GuiEvent& event) -> void {
		dispatchGuiEvent(*luaRuntime, modLocalId, event);
	};
}

int scripting::WrapJsonGui::jsonGui_createGui(lua_State* L) {
	checkArgCount(L, 0, 1);

	gamegui::GuiSettings settings;
	if (!lua_isnoneornil(L, 1))
		readSettings(L, 1, settings);

	std::shared_ptr<gamegui::JsonGuiInstance> gui = getEnvironment(L).gameGui.createJsonGuiInstance(std::move(settings));
	if (gamegui::GuiEventSink sink = makeEventSink(L))
		gui->setEventSink(std::move(sink));

	JsonGuiHandle handle;
	handle.gui = std::move(gui);

	LuaUserdata::create<JsonGuiHandle>(L, std::move(handle));
	return 1;
}

int scripting::WrapJsonGui::jsonGui_getViewSize(lua_State* L) {
	checkArgCount(L, 0, 0);

	const gamegui::GameGui& guiService = getEnvironment(L).gameGui;

	const double width = guiService.getRenderTargetWidth();
	const double height = guiService.getRenderTargetHeight();
	if (width == 0.0 || height == 0.0) {
		lua_pushinteger(L, 0);
		lua_pushinteger(L, 0);
		return 2;
	}

	// The height is always 720; the width follows the aspect ratio. Both round half away from zero.
	const double scale = 720.0 / height;
	lua_pushinteger(L, static_cast<lua_Integer>(std::llround(width * scale)));
	lua_pushinteger(L, static_cast<lua_Integer>(std::llround(height * scale)));
	return 2;
}

int scripting::WrapJsonGui::jsonGui_render(lua_State* L) {
	checkArgCount(L, 2, 3);

	gamegui::JsonGuiInstance& gui = checkGui(L, 1);
	checkType(L, 2, LUA_TTABLE, "table");

	const bool force = optBool(L, 3);

	base::JSONValue document;
	std::string error;
	if (!WrapJson::toJson(L, 2, document, error))
		return luaL_error(L, "failed to convert table to JSON: %s", error.c_str());

	(void)gui.render(document, force);
	return 0;
}

int scripting::WrapJsonGui::jsonGui_isActive(lua_State* L) {
	checkArgCount(L, 1, 1);

	lua_pushboolean(L, checkGui(L, 1).isActive());
	return 1;
}

int scripting::WrapJsonGui::jsonGui_close(lua_State* L) {
	checkArgCount(L, 1, 1);

	checkGui(L, 1).close();
	return 0;
}

int scripting::WrapJsonGui::jsonGui_setHidden(lua_State* L) {
	checkArgCount(L, 2, 2);

	gamegui::JsonGuiInstance& gui = checkGui(L, 1);
	gui.setHidden(optBool(L, 2));
	return 0;
}

int scripting::WrapJsonGui::jsonGui_isHidden(lua_State* L) {
	checkArgCount(L, 1, 1);

	lua_pushboolean(L, checkGui(L, 1).isHidden());
	return 1;
}

int scripting::WrapJsonGui::jsonGui_clearOnCloseCallback(lua_State* L) {
	checkArgCount(L, 1, 1);

	checkGui(L, 1).clearOnCloseCallback();
	return 0;
}

int scripting::WrapJsonGui::jsonGui_getId(lua_State* L) {
	lua_pushinteger(L, checkGui(L, 1).getId());
	return 1;
}

int scripting::WrapJsonGui::jsonGui_getWidgetAbsolutePosition(lua_State* L) {
	checkArgCount(L, 2, 2);

	const gamegui::JsonGuiInstance& gui = checkGui(L, 1);
	checkType(L, 2, LUA_TSTRING, "string");

	const MyGUI::Widget* widget = gui.findWidget(lua_tostring(L, 2));
	if (!widget) {
		lua_pushnil(L);
		lua_pushnil(L);
		return 2;
	}

	// In view units, truncated, as the game does.
	const MyGUI::IntPoint& position = widget->getAbsolutePosition();
	lua_pushinteger(L, gui.toViewUnits(position.left));
	lua_pushinteger(L, gui.toViewUnits(position.top));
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
	checkArgCount(L, 2, 2);

	const JsonGuiHandle& handle = LuaUserdata::check<JsonGuiHandle>(L, 1);
	checkType(L, 2, LUA_TSTRING, "string");

	const char* name = lua_tostring(L, 2);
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

int scripting::WrapJsonGui::jsonWidget_setVisible(lua_State* L) {
	checkArgCount(L, 2, 2);

	checkWidget(L).setVisible(optBool(L, 2));
	return 0;
}

int scripting::WrapJsonGui::jsonWidget_setPosition(lua_State* L) {
	checkArgCount(L, 3, 3);

	MyGUI::Widget& widget = checkWidget(L);
	const JsonWidgetHandle& handle = LuaUserdata::check<JsonWidgetHandle>(L, 1);

	const lua_Integer x = checkInteger(L, 2);
	const lua_Integer y = checkInteger(L, 3);

	// The position is in view units and relative to the parent.
	widget.setPosition(handle.gui->toPixels(static_cast<float>(x)), handle.gui->toPixels(static_cast<float>(y)));
	return 0;
}

int scripting::WrapJsonGui::jsonWidget_setUserString(lua_State* L) {
	checkArgCount(L, 3, 3);

	MyGUI::Widget& widget = checkWidget(L);
	checkType(L, 2, LUA_TSTRING, "string");
	checkType(L, 3, LUA_TSTRING, "string");

	widget.setUserString(lua_tostring(L, 2), lua_tostring(L, 3));
	return 0;
}

int scripting::WrapJsonGui::jsonWidget_getUserString(lua_State* L) {
	checkArgCount(L, 2, 2);

	MyGUI::Widget& widget = checkWidget(L);
	checkType(L, 2, LUA_TSTRING, "string");

	// A key that is not there gives an empty string.
	const std::string value = widget.getUserString(lua_tostring(L, 2));
	lua_pushlstring(L, value.data(), value.size());
	return 1;
}

int scripting::WrapJsonGui::jsonWidget_getName(lua_State* L) {
	const JsonWidgetHandle& handle = LuaUserdata::check<JsonWidgetHandle>(L, 1);
	if (!handle.gui->findWidget(handle.name))
		return luaL_error(L, "JsonWidget does not exist");

	lua_pushlstring(L, handle.name.data(), handle.name.size());
	return 1;
}

// The effect methods only do something on an EffectBox, and on any other widget the game does nothing either.
[[nodiscard]] static gamegui::EffectBoxBehavior* checkEffectBox(lua_State* L, const MyGUI::Widget& widget) {
	const JsonWidgetHandle& handle = scripting::LuaUserdata::check<JsonWidgetHandle>(L, 1);
	return dynamic_cast<gamegui::EffectBoxBehavior*>(handle.gui->findBehavior(&widget));
}

int scripting::WrapJsonGui::jsonWidget_startEffect(lua_State* L) {
	checkArgCount(L, 2, 2);

	const MyGUI::Widget& widget = checkWidget(L);
	checkType(L, 2, LUA_TSTRING, "string");

	if (gamegui::EffectBoxBehavior* box = checkEffectBox(L, widget))
		box->start(lua_tostring(L, 2));

	return 0;
}

int scripting::WrapJsonGui::jsonWidget_stopEffect(lua_State* L) {
	checkArgCount(L, 2, 3);

	const MyGUI::Widget& widget = checkWidget(L);
	checkType(L, 2, LUA_TSTRING, "string");
	const bool immediate = optBool(L, 3);

	if (gamegui::EffectBoxBehavior* box = checkEffectBox(L, widget))
		box->stop(lua_tostring(L, 2), immediate);

	return 0;
}

int scripting::WrapJsonGui::jsonWidget_isEffectPlaying(lua_State* L) {
	checkArgCount(L, 2, 2);

	const MyGUI::Widget& widget = checkWidget(L);
	checkType(L, 2, LUA_TSTRING, "string");

	const gamegui::EffectBoxBehavior* box = checkEffectBox(L, widget);
	lua_pushboolean(L, box && box->isPlaying(lua_tostring(L, 2)));
	return 1;
}

int scripting::WrapJsonGui::jsonWidget_isEffectDone(lua_State* L) {
	checkArgCount(L, 2, 2);

	const MyGUI::Widget& widget = checkWidget(L);
	checkType(L, 2, LUA_TSTRING, "string");

	const gamegui::EffectBoxBehavior* box = checkEffectBox(L, widget);
	lua_pushboolean(L, box && box->isDone(lua_tostring(L, 2)));
	return 1;
}

int scripting::WrapJsonGui::jsonWidget_getEffect(lua_State* L) {
	checkArgCount(L, 2, 2);

	const JsonWidgetHandle& handle = LuaUserdata::check<JsonWidgetHandle>(L, 1);
	const MyGUI::Widget& widget = checkWidget(L);
	checkType(L, 2, LUA_TSTRING, "string");

	const gamegui::EffectBoxBehavior* box = checkEffectBox(L, widget);
	if (!box || !box->find(lua_tostring(L, 2))) {
		lua_pushnil(L);
		return 1;
	}

	EffectHandle effect;
	effect.gui = handle.gui;
	effect.widget = handle.name;
	effect.name = lua_tostring(L, 2);
	LuaUserdata::create<EffectHandle>(L, std::move(effect));
	return 1;
}

[[nodiscard]] static gamegui::EffectInstance* checkEffect(lua_State* L) {
	const EffectHandle& handle = scripting::LuaUserdata::check<EffectHandle>(L, 1);

	const MyGUI::Widget* widget = handle.gui->findWidget(handle.widget);
	const gamegui::EffectBoxBehavior* box = widget ? dynamic_cast<gamegui::EffectBoxBehavior*>(handle.gui->findBehavior(widget)) : nullptr;
	gamegui::EffectInstance* effect = box ? box->find(handle.name) : nullptr;
	if (!effect)
		luaL_error(L, "Effect does not exist");

	return effect;
}

int scripting::WrapJsonGui::effect_start(lua_State* L) {
	(void)checkEffect(L)->start();
	return 0;
}

int scripting::WrapJsonGui::effect_stop(lua_State* L) {
	checkEffect(L)->stop(false);
	return 0;
}

int scripting::WrapJsonGui::effect_stopImmediate(lua_State* L) {
	checkEffect(L)->stop(true);
	return 0;
}

int scripting::WrapJsonGui::effect_destroy(lua_State* L) {
	checkEffect(L)->stop(true);
	return 0;
}

int scripting::WrapJsonGui::effect_isPlaying(lua_State* L) {
	lua_pushboolean(L, checkEffect(L)->isPlaying());
	return 1;
}

int scripting::WrapJsonGui::effect_isDone(lua_State* L) {
	lua_pushboolean(L, !checkEffect(L)->isPlaying());
	return 1;
}

int scripting::WrapJsonGui::effect_exists(lua_State* L) {
	const EffectHandle& handle = LuaUserdata::check<EffectHandle>(L, 1);
	const MyGUI::Widget* widget = handle.gui->findWidget(handle.widget);
	const gamegui::EffectBoxBehavior* box = widget ? dynamic_cast<gamegui::EffectBoxBehavior*>(handle.gui->findBehavior(widget)) : nullptr;

	lua_pushboolean(L, box && box->find(handle.name));
	return 1;
}

// Parameters change the look of the game's particles, which are not reproduced.
int scripting::WrapJsonGui::effect_setParameter(lua_State* L) {
	(void)checkEffect(L);
	return 0;
}

// The offset from the center of the box in view units: x goes right, z goes up.
int scripting::WrapJsonGui::effect_setOffsetPosition(lua_State* L) {
	gamegui::EffectInstance* effect = checkEffect(L);
	const base::Vector3& offset = LuaUserdata::check<base::Vector3>(L, 2);

	const EffectHandle& handle = LuaUserdata::check<EffectHandle>(L, 1);
	const MyGUI::Widget* widget = handle.gui->findWidget(handle.widget);
	const MyGUI::IntSize box = widget->getSize();
	const float unit = static_cast<float>(std::max(std::min(box.width, box.height), 1));

	effect->setOffset(static_cast<float>(handle.gui->toPixels(offset.x)) / unit, 0.0f, static_cast<float>(handle.gui->toPixels(offset.z)) / unit);
	return 0;
}

// The editor has no 3D preview; the PreviewBox shows the icon or thumbnail, or a warning.
int scripting::WrapJsonGui::jsonWidget_setPreview(lua_State* L) {
	checkArgCount(L, 2, 2);

	const JsonWidgetHandle& handle = LuaUserdata::check<JsonWidgetHandle>(L, 1);
	const MyGUI::Widget& widget = checkWidget(L);

	gamegui::PreviewKind kind = gamegui::PreviewKind::Clear;
	std::string value;
	base::JSONValue blueprint;

	switch (lua_type(L, 2)) {
	case LUA_TTABLE: {
		base::JSONValue json;
		std::string error;
		if (!WrapJson::toJson(L, 2, json, error))
			return luaL_error(L, "%s", error.c_str());

		if (gamegui::JsonGui::isEmptyDocument(json)) {
			LOG_WARNING(CATEGORY_GUI, "Passed empty table to previewbox. No blueprint preview window will be created for widget: {}", widget.getName());
			break;
		}

		kind = gamegui::PreviewKind::Blueprint;
		blueprint = std::move(json);
		break;
	}
	case LUA_TSTRING:
		value = lua_tostring(L, 2);
		kind = base::Uuid::fromString(value) ? gamegui::PreviewKind::Item : gamegui::PreviewKind::Path;
		break;
	case LUA_TUSERDATA:
		if (const std::optional<base::Uuid> uuid = LuaUtils::readUuid(L, 2)) {
			value = uuid->toString();
			kind = gamegui::PreviewKind::Item;
		}
		break;
	default:
		break;
	}

	gamegui::PreviewBoxBehavior* preview = dynamic_cast<gamegui::PreviewBoxBehavior*>(handle.gui->findBehavior(&widget));
	if (preview)
		preview->setPreview(kind, std::move(value), std::move(blueprint));
	else
		LOG_WARNING(CATEGORY_GUI, "BlueprintPreview was added to widget not of type 'Canvas'. No blueprint preview window will be created for widget: {}", widget.getName());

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

	guiDefinition->addGetter("id", jsonGui_getId);

	guiDefinition->addMethod("render", jsonGui_render);
	guiDefinition->addMethod("isActive", jsonGui_isActive);
	guiDefinition->addMethod("getWidgetAbsolutePosition", jsonGui_getWidgetAbsolutePosition);
	guiDefinition->addMethod("close", jsonGui_close);
	guiDefinition->addMethod("clearOnCloseCallback", jsonGui_clearOnCloseCallback);
	guiDefinition->addMethod("setHidden", jsonGui_setHidden);
	guiDefinition->addMethod("isHidden", jsonGui_isHidden);
	guiDefinition->addMethod("getWidget", jsonGui_getWidget);
	guiDefinition->addMethod("getWidgetBounds", jsonGui_getWidgetBounds);
	guiDefinition->addMethod("getWidgetPathAt", jsonGui_getWidgetPathAt);

	UserdataDefinition* effectDefinition = userdata.createDefinition("Effect", 1022);
	effectDefinition->bind<EffectHandle>();

	effectDefinition->addMethod("start", effect_start);
	effectDefinition->addMethod("stop", effect_stop);
	effectDefinition->addMethod("stopImmediate", effect_stopImmediate);
	effectDefinition->addMethod("destroy", effect_destroy);
	effectDefinition->addMethod("isPlaying", effect_isPlaying);
	effectDefinition->addMethod("isDone", effect_isDone);
	effectDefinition->addMethod("exists", effect_exists);
	effectDefinition->addMethod("setParameter", effect_setParameter);
	effectDefinition->addMethod("setOffsetPosition", effect_setOffsetPosition);

	UserdataDefinition* widgetDefinition = userdata.createDefinition("JsonWidget", 1019);
	widgetDefinition->bind<JsonWidgetHandle>();

	widgetDefinition->addGetter("name", jsonWidget_getName);

	widgetDefinition->addMethod("setVisible", jsonWidget_setVisible);
	widgetDefinition->addMethod("stopEffect", jsonWidget_stopEffect);
	widgetDefinition->addMethod("startEffect", jsonWidget_startEffect);
	widgetDefinition->addMethod("isEffectPlaying", jsonWidget_isEffectPlaying);
	widgetDefinition->addMethod("isEffectDone", jsonWidget_isEffectDone);
	widgetDefinition->addMethod("getEffect", jsonWidget_getEffect);
	widgetDefinition->addMethod("setPosition", jsonWidget_setPosition);
	widgetDefinition->addMethod("setPreview", jsonWidget_setPreview);
	widgetDefinition->addMethod("setUserString", jsonWidget_setUserString);
	widgetDefinition->addMethod("getUserString", jsonWidget_getUserString);

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	lua_setfield(L, -2, "jsonGui");
}
