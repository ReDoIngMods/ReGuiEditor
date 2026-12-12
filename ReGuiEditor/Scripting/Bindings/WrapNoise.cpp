#include "WrapNoise.hpp"

#include <Scripting/LuaUserdata.hpp>

#include <Base/Math/Constants.hpp>
#include <Base/Math/Interpolation.hpp>
#include <Base/Math/Vector3.hpp>

#include <Base/Noise/NoiseHash.hpp>
#include <Base/Noise/PerlinNoise.hpp>
#include <Base/Noise/Random.hpp>
#include <Base/Noise/SimplexNoise.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

// NOTE: The game's exact hash/noise algorithms are unknown. Outputs are deterministic, but won't match the game's values.

// NOTE: The game's exact hash/noise algorithms are unknown. Outputs are deterministic, but won't match the game's values.

int scripting::WrapNoise::noise_intNoise2d(lua_State* L) {
	const int cellX = static_cast<int>(std::floor(static_cast<float>(luaL_checknumber(L, 1))));
	const int cellY = static_cast<int>(std::floor(static_cast<float>(luaL_checknumber(L, 2))));
	const int32_t seed = static_cast<int32_t>(luaL_checkinteger(L, 3));

	lua_pushnumber(L, static_cast<lua_Number>(base::Noise::hash2d(cellX, cellY, seed)));
	return 1;
}

int scripting::WrapNoise::noise_floatNoise2d(lua_State* L) {
	const int cellX = static_cast<int>(std::floor(static_cast<float>(luaL_checknumber(L, 1))));
	const int cellY = static_cast<int>(std::floor(static_cast<float>(luaL_checknumber(L, 2))));
	const int32_t seed = static_cast<int32_t>(luaL_checkinteger(L, 3));

	const uint32_t hash = base::Noise::hash2d(cellX, cellY, seed);
	lua_pushnumber(L, static_cast<lua_Number>(hash >> 8) / 16777216.0);

	return 1;
}

int scripting::WrapNoise::noise_perlinNoise2d(lua_State* L) {
	const float x = static_cast<float>(luaL_checknumber(L, 1));
	const float y = static_cast<float>(luaL_checknumber(L, 2));
	const int32_t seed = static_cast<int32_t>(luaL_checkinteger(L, 3));

	lua_pushnumber(L, static_cast<lua_Number>(base::Noise::perlin2d(x, y, seed)));
	return 1;
}

int scripting::WrapNoise::noise_octaveNoise2d(lua_State* L) {
	const float x = static_cast<float>(luaL_checknumber(L, 1));
	const float y = static_cast<float>(luaL_checknumber(L, 2));
	const int octaves = static_cast<int>(luaL_checkinteger(L, 3));
	const int32_t seed = static_cast<int32_t>(luaL_checkinteger(L, 4));

	luaL_argcheck(L, octaves >= 1 && octaves <= base::Noise::MAX_OCTAVES, 3, "octaves out of range");

	lua_pushnumber(L, static_cast<lua_Number>(base::Noise::octavePerlin2d(x, y, octaves, seed)));
	return 1;
}

int scripting::WrapNoise::noise_simplexNoise1d(lua_State* L) {
	const float x = static_cast<float>(luaL_checknumber(L, 1));

	lua_pushnumber(L, static_cast<lua_Number>(base::Noise::simplex1d(x)));
	return 1;
}

int scripting::WrapNoise::noise_simplexNoise2d(lua_State* L) {
	const float x = static_cast<float>(luaL_checknumber(L, 1));
	const float y = static_cast<float>(luaL_checknumber(L, 2));

	lua_pushnumber(L, static_cast<lua_Number>(base::Noise::simplex2d(x, y)));
	return 1;
}

int scripting::WrapNoise::noise_simplexNoise3d(lua_State* L) {
	const float x = static_cast<float>(luaL_checknumber(L, 1));
	const float y = static_cast<float>(luaL_checknumber(L, 2));
	const float z = static_cast<float>(luaL_checknumber(L, 3));

	lua_pushnumber(L, static_cast<lua_Number>(base::Noise::simplex3d(x, y, z)));
	return 1;
}

int scripting::WrapNoise::noise_randomRange(lua_State* L) {
	const float min = static_cast<float>(luaL_checknumber(L, 1));
	const float max = static_cast<float>(luaL_checknumber(L, 2));

	lua_pushnumber(L, static_cast<lua_Number>(base::Math::lerp(min, max, base::Noise::randomUnitFloat())));
	return 1;
}

int scripting::WrapNoise::noise_randomNormalDistribution(lua_State* L) {
	const float mean = static_cast<float>(luaL_checknumber(L, 1));
	const float deviation = static_cast<float>(luaL_checknumber(L, 2));

	lua_pushnumber(L, static_cast<lua_Number>(base::Noise::randomNormal(mean, deviation)));
	return 1;
}

int scripting::WrapNoise::noise_gunSpread(lua_State* L) {
	const base::Vector3& direction = LuaUserdata::check<base::Vector3>(L, 1);
	const float spread = static_cast<float>(luaL_checknumber(L, 2)) * base::Math::DEGREES_TO_RADIANS<float>;

	const float length = direction.length();
	if (length <= 0.0f) {
		LuaUserdata::create<base::Vector3>(L, direction);
		return 1;
	}

	const base::Vector3 forward = direction / length;
	const base::Vector3 helper = std::abs(forward.z) < 0.9f ? base::Vector3(0.0f, 0.0f, 1.0f) : base::Vector3(1.0f, 0.0f, 0.0f);
	const base::Vector3 tangent = forward.cross(helper);
	const base::Vector3 right = tangent / tangent.length();
	const base::Vector3 up = forward.cross(right);

	const float cosTheta = base::Math::lerp(1.0f, std::cos(spread), base::Noise::randomUnitFloat());
	const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
	const float phi = base::Noise::randomUnitFloat() * 2.0f * base::Math::PI<float>;

	const base::Vector3 offset = (right * std::cos(phi) + up * std::sin(phi)) * sinTheta;

	LuaUserdata::create<base::Vector3>(L, (forward * cosTheta + offset) * length);
	return 1;
}

void scripting::WrapNoise::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "floatNoise2d",             noise_floatNoise2d },
		{ "gunSpread",                noise_gunSpread },
		{ "intNoise2d",               noise_intNoise2d },
		{ "octaveNoise2d",            noise_octaveNoise2d },
		{ "perlinNoise2d",            noise_perlinNoise2d },
		{ "randomNormalDistribution", noise_randomNormalDistribution },
		{ "randomRange",              noise_randomRange },
		{ "simplexNoise1d",           noise_simplexNoise1d },
		{ "simplexNoise2d",           noise_simplexNoise2d },
		{ "simplexNoise3d",           noise_simplexNoise3d },

		{ nullptr, nullptr }
	};

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	lua_setfield(L, -2, "noise");
}

