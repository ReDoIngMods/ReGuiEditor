#pragma once
#include "../LuaUserdata.hpp"

#include <Render/Common/Color.hpp>
#include <cstdint>
#include <LuaJIT/lua.h>

namespace scripting {
	class WrapColor final {
		static rend::Color& checkColor(lua_State* L, int index);
		static float checkFloat(lua_State* L, int index);
		static int pushColor(lua_State* L, const rend::Color& value);
		static rend::Color fromRgba(uint32_t value);
		static bool parseHex(const char* text, rend::Color& output);
		static uint8_t toByte(float channel);
		static int color_new(lua_State* L);
		static int color_lerp(lua_State* L);
		static uint32_t toRgba(const rend::Color& color);
		static int color_getHexStr(lua_State* L);
		static int color_getUintRgba(lua_State* L);
		static int color_getGuiColorStr(lua_State* L);
		static int color_add(lua_State* L);
		static int color_sub(lua_State* L);
		static int color_mul(lua_State* L);
		static int color_div(lua_State* L);
		static int color_eq(lua_State* L);
		static int color_tostring(lua_State* L);
	public:
		static void wrap(lua_State* L, UserdataRegistry& registry);
	};
}
