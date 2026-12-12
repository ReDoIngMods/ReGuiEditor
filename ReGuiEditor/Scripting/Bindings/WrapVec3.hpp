#pragma once
#include "../LuaUserdata.hpp"

#include <LuaJIT/lua.h>

namespace scripting {
	class WrapVec3 final {
		static int vec3_new(lua_State* L);
		static int vec3_zero(lua_State* L);
		static int vec3_one(lua_State* L);
		static int vec3_length(lua_State* L);
		static int vec3_length2(lua_State* L);
		static int vec3_dot(lua_State* L);
		static int vec3_cross(lua_State* L);
		static int vec3_lerp(lua_State* L);
		static int vec3_abs(lua_State* L);
		static int vec3_ceil(lua_State* L);
		static int vec3_floor(lua_State* L);
		static int vec3_normalize(lua_State* L);
		static int vec3_safeNormalize(lua_State* L);
		static int vec3_min(lua_State* L);
		static int vec3_max(lua_State* L);
		static int vec3_closestAxis(lua_State* L);
		static int vec3_getDistance(lua_State* L);
		static int vec3_getDistanceSquared(lua_State* L);
		static int vec3_fuzzyEquals(lua_State* L);
		static int vec3_bezier2(lua_State* L);
		static int vec3_bezier3(lua_State* L);
		static int vec3_rotate(lua_State* L);
		static int vec3_rotateX(lua_State* L);
		static int vec3_rotateY(lua_State* L);
		static int vec3_rotateZ(lua_State* L);
		static int vec3_getRotation(lua_State* L);
		template <typename VectorOp, typename ScalarOp>
		static int vec3_binary(lua_State* L, VectorOp vectorOp, ScalarOp scalarOp, bool commutative);
		static int vec3_add(lua_State* L);
		static int vec3_sub(lua_State* L);
		static int vec3_mul(lua_State* L);
		static int vec3_div(lua_State* L);
		static int vec3_unm(lua_State* L);
		static int vec3_eq(lua_State* L);
		static int vec3_lt(lua_State* L);
		static int vec3_tostring(lua_State* L);
	public:
		static void wrap(lua_State* L, UserdataRegistry& registry);
	};
}
