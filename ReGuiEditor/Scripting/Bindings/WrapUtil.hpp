#pragma once

#include <cstddef>
#include <LuaJIT/lua.h>

namespace scripting {
	class WrapUtil final {
		static size_t countCodePoints(const char* text, size_t length);
		static int util_clamp(lua_State* L);
		static int util_lerp(lua_State* L);
		static int util_positiveModulo(lua_State* L);
		static int util_smoothstep(lua_State* L);
		static int util_smootherstep(lua_State* L);
		static int util_easing(lua_State* L);
		static int util_bezier2(lua_State* L);
		static int util_bezier3(lua_State* L);
		static int util_axesToQuat(lua_State* L);
		static int util_geometricMedian(lua_State* L);
		static int util_hash(lua_State* L);
		static int util_utf8StringLength(lua_State* L);
		static int util_clampUtf8String(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
