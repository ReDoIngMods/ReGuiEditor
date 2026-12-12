#pragma once
#include "../LuaUserdata.hpp"

#include <Base/Math/Quaternion.hpp>
#include <LuaJIT/lua.h>

namespace scripting {
	class WrapQuat final {
		static int quat_new(lua_State* L);
		static int quat_identity(lua_State* L);
		static int quat_angleAxis(lua_State* L);
		static int quat_fromEuler(lua_State* L);
		static int quat_lookRotation(lua_State* L);
		static int quat_slerp(lua_State* L);
		static base::Quaternion axisRotation(int axis, int quarterTurns);
		template <int Axis, int QuarterTurns>
		static int quat_fixedRotation(lua_State* L);
		static int quat_inverse(lua_State* L);
		static int quat_normalize(lua_State* L);
		static int quat_safeNormalize(lua_State* L);
		static int quat_round90(lua_State* L);
		static int quat_getRight(lua_State* L);
		static int quat_getUp(lua_State* L);
		static int quat_getAt(lua_State* L);
		static int quat_mul(lua_State* L);
		static int quat_eq(lua_State* L);
		static int quat_tostring(lua_State* L);
	public:
		static void wrap(lua_State* L, UserdataRegistry& registry);
	};
}
