#pragma once

#include <LuaJIT/lua.h>

namespace scripting {
	class WrapNoise final {
		static int noise_intNoise2d(lua_State* L);
		static int noise_floatNoise2d(lua_State* L);
		static int noise_perlinNoise2d(lua_State* L);
		static int noise_octaveNoise2d(lua_State* L);
		static int noise_simplexNoise1d(lua_State* L);
		static int noise_simplexNoise2d(lua_State* L);
		static int noise_simplexNoise3d(lua_State* L);
		static int noise_randomRange(lua_State* L);
		static int noise_randomNormalDistribution(lua_State* L);
		static int noise_gunSpread(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
