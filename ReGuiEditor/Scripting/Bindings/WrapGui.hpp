#pragma once
#include <LuaJIT/lua.h>

#include <array>
#include <cstddef>
#include <string>
#include <utility>

namespace gamegui {
	class LayoutGuiInstance;
}

namespace scripting {
	class UserdataDefinition;

	// `sm.gui`, and the GuiInterface of `sm.gui.createGuiFromLayout`: the game's older GUI, whose widgets are the ones of a MyGUI layout.
	// `sm.gui.createGui` and `sm.gui.widgets` are deprecated in the game and do nothing there, so they are not here.
	class WrapGui final {
		// Methods that work in the game but need what the editor does not have (containers, 3D previews): they do nothing, and say so once.
		static constexpr auto UNSUPPORTED_METHODS = std::to_array<const char*>({
			"setGridMouseFocusCallback", "setMeshPreview"
		});

		// The functions of sm.gui that only matter in a running game.
		static constexpr auto INERT_FUNCTIONS = std::to_array<const char*>({
			"setInteractionText", "setCenterIcon", "hideGui", "hideHotbar", "blockInGameMenu", "exitToMenu", "startFadeToBlack",
			"startFadeToBlackWaitForWorld", "endFadeToBlack", "setProgressFraction", "setCharacterDebugText", "bindDisplayMessageCallback"
		});

		static gamegui::LayoutGuiInstance& checkGui(lua_State* L);
		[[nodiscard]] static std::string checkString(lua_State* L, int index);
		static void reportMissing(const char* method, const std::string& widget);

		template <size_t Index>
		static int gui_unsupported(lua_State* L);

		// The game has setData but leaves it unimplemented: it does nothing, quietly.
		static int gui_unimplemented(lua_State* L);

		template <size_t Index>
		static int sm_gui_inert(lua_State* L);

		template <size_t... Indices>
		static void addGuiStubs(UserdataDefinition* definition, std::index_sequence<Indices...>);

		template <size_t... Indices>
		static void addInertFunctions(lua_State* L, std::index_sequence<Indices...>);

		// sm.gui
		static int sm_gui_createGuiFromLayout(lua_State* L);
		static int sm_gui_getScreenSize(lua_State* L);
		static int sm_gui_chatMessage(lua_State* L);
		static int sm_gui_displayAlertText(lua_State* L);
		static int sm_gui_getKeyBinding(lua_State* L);
		static int sm_gui_translateLocalizationTags(lua_State* L);
		static int sm_gui_getCurrentLanguage(lua_State* L);
		static int sm_gui_computeTextSize(lua_State* L);
		static int sm_gui_ticksToTimeString(lua_State* L);
		static int sm_gui_formatDistance(lua_State* L);
		static int sm_gui_getItemIconFromUuid(lua_State* L);

		// GuiInterface
		static int gui_open(lua_State* L);
		static int gui_close(lua_State* L);
		static int gui_destroy(lua_State* L);
		static int gui_isActive(lua_State* L);
		static int gui_setHidden(lua_State* L);
		static int gui_isHidden(lua_State* L);
		static int gui_setOnCloseCallback(lua_State* L);
		static int gui_setOnOpenCallback(lua_State* L);
		static int gui_clearOnCloseCallback(lua_State* L);
		static int gui_setText(lua_State* L);
		static int gui_setVisible(lua_State* L);
		static int gui_setButtonCallback(lua_State* L);
		static int gui_setButtonState(lua_State* L);
		static int gui_setWidgetState(lua_State* L);
		static int gui_setImage(lua_State* L);
		static int gui_setIconImage(lua_State* L);
		static int gui_setColor(lua_State* L);
		static int gui_setTextChangedCallback(lua_State* L);
		static int gui_setTextAcceptedCallback(lua_State* L);
		static int gui_setFocus(lua_State* L);
		static int gui_getWidgetAbsolutePosition(lua_State* L);
		static int gui_createHorizontalSlider(lua_State* L);
		static int gui_setSliderData(lua_State* L);
		static int gui_setSliderPosition(lua_State* L);
		static int gui_setSliderRangeLimit(lua_State* L);
		static int gui_setSliderCallback(lua_State* L);
		static int gui_setContainer(lua_State* L);
		static int gui_setContainers(lua_State* L);
		static int gui_setAllowDrop(lua_State* L);
		static int gui_setItemIcon(lua_State* L);
		static int gui_createDropDown(lua_State* L);
		static int gui_setSelectedDropDownItem(lua_State* L);
		static int gui_createGridFromJson(lua_State* L);
		static int gui_setGridItem(lua_State* L);
		static int gui_clearGrid(lua_State* L);
		static int gui_addGridItemsFromFile(lua_State* L);
		static int gui_setGridButtonCallback(lua_State* L);
		static int gui_setGridItemClickedCallback(lua_State* L);
		static int gui_playEffect(lua_State* L);
		static int gui_playGridEffect(lua_State* L);
		static int gui_stopEffect(lua_State* L);
		static int gui_setOpenCloseEffect(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
