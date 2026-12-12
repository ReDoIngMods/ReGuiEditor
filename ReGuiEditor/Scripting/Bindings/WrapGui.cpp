#include "WrapGui.hpp"

#include "WrapJsonGui.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <GameGui/GameGui.hpp>
#include <GameGui/LayoutGui/LayoutGuiInstance.hpp>
#include <GameGui/Widgets/ItemIcons.hpp>

#include <Render/Common/Color.hpp>

#include <Scripting/LuaRuntime.hpp>
#include <Scripting/LuaUserdata.hpp>
#include <Scripting/LuaUtil.hpp>

#include <MyGui/MyGUI_Colour.h>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>

struct LayoutGuiHandle {
	std::shared_ptr<gamegui::LayoutGuiInstance> gui;
};

// The game runs at 40 ticks a second.
constexpr int TICKS_PER_SECOND = 40;
constexpr int SECONDS_PER_MINUTE = 60;
constexpr int SECONDS_PER_HOUR = 3600;
constexpr double METERS_PER_KILOMETER = 1000.0;

constexpr const char* DEFAULT_FONT = "Default";

gamegui::LayoutGuiInstance& scripting::WrapGui::checkGui(lua_State* L) {
	return *LuaUserdata::check<LayoutGuiHandle>(L, 1).gui;
}

std::string scripting::WrapGui::checkString(lua_State* L, int index) {
	size_t length = 0;
	const char* text = luaL_checklstring(L, index, &length);
	return std::string(text, length);
}

void scripting::WrapGui::reportMissing(const char* method, const std::string& widget) {
	LOG_WARNING(CATEGORY_GUI, "GuiInterface:{}: the layout has no widget '{}' that can do it.", method, widget);
}

template <size_t Index>
int scripting::WrapGui::gui_unsupported(lua_State* L) {
	static bool hasWarned = false;
	if (!hasWarned) {
		hasWarned = true;
		LOG_WARNING(CATEGORY_GUI, "GuiInterface:{} is not supported by the editor and does nothing.", UNSUPPORTED_METHODS[Index]);
	}

	(void)L;
	return 0;
}

int scripting::WrapGui::gui_unimplemented(lua_State* L) {
	(void)L;
	return 0;
}

template <size_t Index>
int scripting::WrapGui::sm_gui_inert(lua_State* L) {
	(void)L;
	return 0;
}

template <size_t... Indices>
void scripting::WrapGui::addGuiStubs(UserdataDefinition* definition, std::index_sequence<Indices...>) {
	(definition->addMethod(UNSUPPORTED_METHODS[Indices], gui_unsupported<Indices>), ...);
}

template <size_t... Indices>
void scripting::WrapGui::addInertFunctions(lua_State* L, std::index_sequence<Indices...>) {
	((lua_pushcfunction(L, sm_gui_inert<Indices>), lua_setfield(L, -2, INERT_FUNCTIONS[Indices])), ...);
}

int scripting::WrapGui::sm_gui_createGuiFromLayout(lua_State* L) {
	const std::string layout = checkString(L, 1);
	const bool destroyOnClose = !lua_isnoneornil(L, 2) && (luaL_checktype(L, 2, LUA_TBOOLEAN), lua_toboolean(L, 2) != 0);

	gamegui::GuiSettings settings;
	if (!lua_isnoneornil(L, 3))
		WrapJsonGui::readSettings(L, 3, settings);

	std::shared_ptr<gamegui::LayoutGuiInstance> gui = getEnvironment(L).gameGui.createLayoutGuiInstance(layout, destroyOnClose, std::move(settings));
	if (!gui)
		return luaL_error(L, "Failed to create a GuiInterface from the layout '%s'", layout.c_str());

	if (gamegui::GuiEventSink sink = WrapJsonGui::makeEventSink(L))
		gui->setEventSink(std::move(sink));

	LuaUserdata::create<LayoutGuiHandle>(L, LayoutGuiHandle{ std::move(gui) });
	return 1;
}

int scripting::WrapGui::sm_gui_getScreenSize(lua_State* L) {
	const gamegui::GameGui& gameGui = getEnvironment(L).gameGui;

	lua_pushnumber(L, gameGui.getRenderTargetWidth());
	lua_pushnumber(L, gameGui.getRenderTargetHeight());
	return 2;
}

// There is no chat or alert line in the editor; the messages go to the log.
int scripting::WrapGui::sm_gui_chatMessage(lua_State* L) {
	LOG_INFO(CATEGORY_GUI, "[Chat] {}", getEnvironment(L).gameGui.translateTags(checkString(L, 1)));
	return 0;
}

int scripting::WrapGui::sm_gui_displayAlertText(lua_State* L) {
	LOG_INFO(CATEGORY_GUI, "[Alert] {}", getEnvironment(L).gameGui.translateTags(checkString(L, 1)));
	return 0;
}

int scripting::WrapGui::sm_gui_getKeyBinding(lua_State* L) {
	const std::string key = getEnvironment(L).gameGui.getKeyBinding(checkString(L, 1));

	// The second argument asks for the markup that draws the key as a key cap.
	const bool asMarkup = !lua_isnoneornil(L, 2) && lua_toboolean(L, 2) != 0;
	const std::string text = asMarkup ? std::format("<p textShadow='false' bg='gui_keybinds_bg' color='#ffffff' spacing='4'>{}</p>", key) : key;

	lua_pushlstring(L, text.data(), text.size());
	return 1;
}

int scripting::WrapGui::sm_gui_translateLocalizationTags(lua_State* L) {
	const std::string text = getEnvironment(L).gameGui.translateTags(checkString(L, 1));

	lua_pushlstring(L, text.data(), text.size());
	return 1;
}

int scripting::WrapGui::sm_gui_getCurrentLanguage(lua_State* L) {
	const std::string folder = getEnvironment(L).gameGui.getLanguageFolder();

	lua_pushlstring(L, folder.data(), folder.size());
	return 1;
}

// computeTextSize( text, font, align, width ): the alignment does not change the size.
int scripting::WrapGui::sm_gui_computeTextSize(lua_State* L) {
	const std::string text = checkString(L, 1);
	const std::string font = lua_isnoneornil(L, 2) ? std::string(DEFAULT_FONT) : checkString(L, 2);
	const int width = lua_isnoneornil(L, 4) ? 0 : static_cast<int>(luaL_checknumber(L, 4));

	const auto [textWidth, textHeight] = getEnvironment(L).gameGui.computeTextSize(text, font, width);
	lua_pushinteger(L, textWidth);
	lua_pushinteger(L, textHeight);
	return 2;
}

int scripting::WrapGui::sm_gui_ticksToTimeString(lua_State* L) {
	const int seconds = static_cast<int>(luaL_checknumber(L, 1)) / TICKS_PER_SECOND;

	const std::string text = seconds >= SECONDS_PER_HOUR
		? std::format("{}:{:02}:{:02}", seconds / SECONDS_PER_HOUR, seconds % SECONDS_PER_HOUR / SECONDS_PER_MINUTE, seconds % SECONDS_PER_MINUTE)
		: std::format("{}:{:02}", seconds / SECONDS_PER_MINUTE, seconds % SECONDS_PER_MINUTE);

	lua_pushlstring(L, text.data(), text.size());
	return 1;
}

int scripting::WrapGui::sm_gui_formatDistance(lua_State* L) {
	const double meters = luaL_checknumber(L, 1);

	const std::string text = meters >= METERS_PER_KILOMETER
		? std::format("{:.1f} km", meters / METERS_PER_KILOMETER)
		: std::format("{} m", static_cast<long long>(std::llround(meters)));

	lua_pushlstring(L, text.data(), text.size());
	return 1;
}

// Returns the image set, the group and the name that show the icon of an item on an ImageBox, or nil if it has none.
int scripting::WrapGui::sm_gui_getItemIconFromUuid(lua_State* L) {
	const std::optional<base::Uuid> uuid = LuaUtils::readUuid(L, 1);
	if (!uuid)
		return luaL_argerror(L, 1, lua_pushfstring(L, "Uuid expected, got %s", luaL_typename(L, 1)));

	const std::optional<gamegui::ItemIcons::Icon> icon = gamegui::ItemIcons::find(*uuid);
	if (!icon) {
		lua_pushnil(L);
		return 1;
	}

	lua_pushlstring(L, icon->resource.data(), icon->resource.size());
	lua_pushlstring(L, icon->group.data(), icon->group.size());
	lua_pushlstring(L, icon->name.data(), icon->name.size());
	return 3;
}

int scripting::WrapGui::gui_open(lua_State* L) {
	checkGui(L).open();
	return 0;
}

int scripting::WrapGui::gui_close(lua_State* L) {
	checkGui(L).close();
	return 0;
}

int scripting::WrapGui::gui_destroy(lua_State* L) {
	checkGui(L).destroy();
	return 0;
}

int scripting::WrapGui::gui_isActive(lua_State* L) {
	lua_pushboolean(L, checkGui(L).isActive());
	return 1;
}

int scripting::WrapGui::gui_setHidden(lua_State* L) {
	luaL_checktype(L, 2, LUA_TBOOLEAN);

	checkGui(L).setHidden(lua_toboolean(L, 2) != 0);
	return 0;
}

int scripting::WrapGui::gui_isHidden(lua_State* L) {
	lua_pushboolean(L, checkGui(L).isHidden());
	return 1;
}

int scripting::WrapGui::gui_setOnCloseCallback(lua_State* L) {
	checkGui(L).setOnCloseCallback(checkString(L, 2));
	return 0;
}

int scripting::WrapGui::gui_setOnOpenCallback(lua_State* L) {
	checkGui(L).setOnOpenCallback(checkString(L, 2));
	return 0;
}

int scripting::WrapGui::gui_clearOnCloseCallback(lua_State* L) {
	checkGui(L).clearOnCloseCallback();
	return 0;
}

int scripting::WrapGui::gui_setText(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setText(name, checkString(L, 3)))
		reportMissing("setText", name);

	return 0;
}

int scripting::WrapGui::gui_setVisible(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);
	luaL_checktype(L, 3, LUA_TBOOLEAN);

	if (!gui.setVisible(name, lua_toboolean(L, 3) != 0))
		reportMissing("setVisible", name);

	return 0;
}

int scripting::WrapGui::gui_setButtonCallback(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setButtonCallback(name, checkString(L, 3)))
		reportMissing("setButtonCallback", name);

	return 0;
}

int scripting::WrapGui::gui_setButtonState(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);
	luaL_checktype(L, 3, LUA_TBOOLEAN);

	if (!gui.setButtonState(name, lua_toboolean(L, 3) != 0))
		reportMissing("setButtonState", name);

	return 0;
}

int scripting::WrapGui::gui_setWidgetState(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setWidgetState(name, checkString(L, 3)))
		reportMissing("setWidgetState", name);

	return 0;
}

int scripting::WrapGui::gui_setImage(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setImage(name, checkString(L, 3)))
		reportMissing("setImage", name);

	return 0;
}

int scripting::WrapGui::gui_setIconImage(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	const std::optional<base::Uuid> uuid = LuaUtils::readUuid(L, 3);
	if (!uuid)
		return luaL_argerror(L, 3, lua_pushfstring(L, "Uuid expected, got %s", luaL_typename(L, 3)));

	if (!gui.setIconImage(name, *uuid))
		reportMissing("setIconImage", name);

	return 0;
}

// The colour is a Color, or a string of "r g b a" as the layouts write it.
int scripting::WrapGui::gui_setColor(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	MyGUI::Colour colour;
	if (const rend::Color* color = LuaUserdata::test<rend::Color>(L, 3))
		colour = MyGUI::Colour(color->r, color->g, color->b, color->a);
	else
		colour = MyGUI::Colour::parse(checkString(L, 3));

	if (!gui.setColour(name, colour))
		reportMissing("setColor", name);

	return 0;
}

int scripting::WrapGui::gui_setTextChangedCallback(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setTextEditCallback(name, checkString(L, 3)))
		reportMissing("setTextChangedCallback", name);

	return 0;
}

int scripting::WrapGui::gui_setTextAcceptedCallback(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setTextEnterCallback(name, checkString(L, 3)))
		reportMissing("setTextAcceptedCallback", name);

	return 0;
}

int scripting::WrapGui::gui_setFocus(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setFocus(name))
		reportMissing("setFocus", name);

	return 0;
}

int scripting::WrapGui::gui_getWidgetAbsolutePosition(lua_State* L) {
	const gamegui::LayoutGuiInstance& gui = checkGui(L);

	int x = 0;
	int y = 0;
	if (!gui.getAbsolutePosition(checkString(L, 2), x, y)) {
		lua_pushnil(L);
		lua_pushnil(L);
		return 2;
	}

	lua_pushinteger(L, x);
	lua_pushinteger(L, y);
	return 2;
}

int scripting::WrapGui::gui_createHorizontalSlider(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);
	const int range = static_cast<int>(luaL_checkinteger(L, 3));
	const int position = static_cast<int>(luaL_checkinteger(L, 4));

	if (!gui.createHorizontalSlider(name, range, position, checkString(L, 5)))
		reportMissing("createHorizontalSlider", name);

	return 0;
}

int scripting::WrapGui::gui_setSliderData(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);
	const int range = static_cast<int>(luaL_checkinteger(L, 3));
	const int position = static_cast<int>(luaL_checkinteger(L, 4));

	if (!gui.setSliderData(name, range, position))
		reportMissing("setSliderData", name);

	return 0;
}

int scripting::WrapGui::gui_setSliderPosition(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setSliderPosition(name, static_cast<int>(luaL_checkinteger(L, 3))))
		reportMissing("setSliderPosition", name);

	return 0;
}

int scripting::WrapGui::gui_setSliderRangeLimit(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setSliderRangeLimit(name, static_cast<int>(luaL_checkinteger(L, 3))))
		reportMissing("setSliderRangeLimit", name);

	return 0;
}

int scripting::WrapGui::gui_setSliderCallback(lua_State* L) {
	gamegui::LayoutGuiInstance& gui = checkGui(L);
	const std::string name = checkString(L, 2);

	if (!gui.setSliderCallback(name, checkString(L, 3)))
		reportMissing("setSliderCallback", name);

	return 0;
}

void scripting::WrapGui::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "createGuiFromLayout", sm_gui_createGuiFromLayout },
		{ "getScreenSize", sm_gui_getScreenSize },
		{ "chatMessage", sm_gui_chatMessage },
		{ "displayAlertText", sm_gui_displayAlertText },
		{ "getKeyBinding", sm_gui_getKeyBinding },
		{ "translateLocalizationTags", sm_gui_translateLocalizationTags },
		{ "getCurrentLanguage", sm_gui_getCurrentLanguage },
		{ "computeTextSize", sm_gui_computeTextSize },
		{ "ticksToTimeString", sm_gui_ticksToTimeString },
		{ "formatDistance", sm_gui_formatDistance },
		{ "getItemIconFromUuid", sm_gui_getItemIconFromUuid },

		{ nullptr, nullptr }
	};

	UserdataRegistry& userdata = getEnvironment(L).runtime.getUserdataRegistry();

	UserdataDefinition* definition = userdata.createDefinition("GuiInterface", 1021);
	definition->bind<LayoutGuiHandle>();

	definition->addMethod("open", gui_open);
	definition->addMethod("close", gui_close);
	definition->addMethod("destroy", gui_destroy);
	definition->addMethod("isActive", gui_isActive);
	definition->addMethod("setHidden", gui_setHidden);
	definition->addMethod("isHidden", gui_isHidden);
	definition->addMethod("setOnCloseCallback", gui_setOnCloseCallback);
	definition->addMethod("setOnOpenCallback", gui_setOnOpenCallback);
	definition->addMethod("clearOnCloseCallback", gui_clearOnCloseCallback);
	definition->addMethod("setText", gui_setText);
	definition->addMethod("setVisible", gui_setVisible);
	definition->addMethod("setButtonCallback", gui_setButtonCallback);
	definition->addMethod("setButtonState", gui_setButtonState);
	definition->addMethod("setWidgetState", gui_setWidgetState);
	definition->addMethod("setImage", gui_setImage);
	definition->addMethod("setIconImage", gui_setIconImage);
	definition->addMethod("setColor", gui_setColor);
	definition->addMethod("setTextChangedCallback", gui_setTextChangedCallback);
	definition->addMethod("setTextAcceptedCallback", gui_setTextAcceptedCallback);
	definition->addMethod("setFocus", gui_setFocus);
	definition->addMethod("getWidgetAbsolutePosition", gui_getWidgetAbsolutePosition);
	definition->addMethod("createHorizontalSlider", gui_createHorizontalSlider);
	definition->addMethod("setSliderData", gui_setSliderData);
	definition->addMethod("setSliderPosition", gui_setSliderPosition);
	definition->addMethod("setSliderRangeLimit", gui_setSliderRangeLimit);
	definition->addMethod("setSliderCallback", gui_setSliderCallback);

	addGuiStubs(definition, std::make_index_sequence<UNSUPPORTED_METHODS.size()>());
	definition->addMethod("setData", gui_unimplemented);

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	addInertFunctions(L, std::make_index_sequence<INERT_FUNCTIONS.size()>());

	// The states a widget can be set to.
	lua_newtable(L);
	for (const char* state : { "normal", "highlighted", "pushed", "disabled", "normal_checked", "highlighted_checked", "pushed_checked", "disabled_checked" }) {
		lua_pushstring(L, state);
		lua_setfield(L, -2, state);
	}

	lua_setfield(L, -2, "widgetStates");

	lua_setfield(L, -2, "gui");
}
