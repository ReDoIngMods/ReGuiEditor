#include "WrapQuat.hpp"

#include <Scripting/LuaRuntime.hpp>

#include <Scripting/LuaUserdata.hpp>

#include <Base/Math/Constants.hpp>
#include <Base/Math/Quaternion.hpp>
#include <Base/Math/Vector3.hpp>


#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>

int scripting::WrapQuat::quat_new(lua_State* L) {
	if (LuaUserdata::test<base::Quaternion>(L, 1)) {
		base::Quaternion& quat = LuaUserdata::check<base::Quaternion>(L, 1);
		LuaUserdata::create<base::Quaternion>(L, quat);

		return 1;
	}

	const float x = static_cast<float>(luaL_checknumber(L, 1));
	const float y = static_cast<float>(luaL_checknumber(L, 2));
	const float z = static_cast<float>(luaL_checknumber(L, 3));
	const float w = static_cast<float>(luaL_checknumber(L, 4));

	LuaUserdata::create<base::Quaternion>(L, x, y, z, w);
	return 1;
}

int scripting::WrapQuat::quat_identity(lua_State* L) {
	LuaUserdata::create<base::Quaternion>(L, base::Quaternion::identity());
	return 1;
}

int scripting::WrapQuat::quat_angleAxis(lua_State* L) {
	const float angle = static_cast<float>(luaL_checknumber(L, 1)) * base::Math::DEGREES_TO_RADIANS<float>;
	const base::Vector3& axis = LuaUserdata::check<base::Vector3>(L, 2);

	LuaUserdata::create<base::Quaternion>(L, base::Quaternion::angleAxis(angle, axis));
	return 1;
}

int scripting::WrapQuat::quat_fromEuler(lua_State* L) {
	LuaUserdata::create<base::Quaternion>(L, base::Quaternion::fromEuler(LuaUserdata::check<base::Vector3>(L, 1) * base::Math::DEGREES_TO_RADIANS<float>));

	return 1;
}

int scripting::WrapQuat::quat_lookRotation(lua_State* L) {
	const base::Vector3& forward = LuaUserdata::check<base::Vector3>(L, 1);
	const base::Vector3& up = LuaUserdata::check<base::Vector3>(L, 2);

	LuaUserdata::create<base::Quaternion>(L, base::Quaternion::lookRotation(forward, up));
	return 1;
}

int scripting::WrapQuat::quat_slerp(lua_State* L) {
	const base::Quaternion& from = LuaUserdata::check<base::Quaternion>(L, 1);
	const base::Quaternion& to = LuaUserdata::check<base::Quaternion>(L, 2);

	const float t = static_cast<float>(luaL_checknumber(L, 3));
	LuaUserdata::create<base::Quaternion>(L, base::Quaternion::slerp(from, to, t));

	return 1;
}

base::Quaternion scripting::WrapQuat::axisRotation(int axis, int quarterTurns) {
	static constexpr auto AXES = std::to_array<base::Vector3>({
		{ 1.0f, 0.0f, 0.0f },
		{ 0.0f, 1.0f, 0.0f },
		{ 0.0f, 0.0f, 1.0f }
	});

	if (axis < 0 || axis >= static_cast<int>(AXES.size()))
		return base::Quaternion::identity();

	return base::Quaternion::angleAxis(static_cast<float>(quarterTurns) * base::Math::HALF_PI<float>, AXES[axis]);
}

template <int Axis, int QuarterTurns>
int scripting::WrapQuat::quat_fixedRotation(lua_State* L) {
	LuaUserdata::create<base::Quaternion>(L, axisRotation(Axis, QuarterTurns));
	return 1;
}

int scripting::WrapQuat::quat_inverse(lua_State* L) {
	LuaUserdata::create<base::Quaternion>(L, LuaUserdata::check<base::Quaternion>(L, 1).inverse());
	return 1;
}

int scripting::WrapQuat::quat_normalize(lua_State* L) {
	LuaUserdata::create<base::Quaternion>(L, LuaUserdata::check<base::Quaternion>(L, 1).normalize());
	return 1;
}

int scripting::WrapQuat::quat_safeNormalize(lua_State* L) {
	const base::Quaternion& quat = LuaUserdata::check<base::Quaternion>(L, 1);
	const base::Quaternion& fallback = LuaUserdata::check<base::Quaternion>(L, 2);

	if (quat.length2() > 1e-6f)
		LuaUserdata::create<base::Quaternion>(L, quat.normalize());
	else
		LuaUserdata::create<base::Quaternion>(L, fallback);

	return 1;
}

int scripting::WrapQuat::quat_round90(lua_State* L) {
	static const std::vector<base::Quaternion> ORIENTATIONS = {
		{ 0,           0,          0,          1         },
		{ 0,           0,          0.707107f,  0.707107f },
		{ 0,           0,          1,          0         },
		{ 0,           0,          0.707107f, -0.707107f },

		{ 0,           0.707107f,  0,          0.707107f },
		{ 0.5f,        0.5f,       0.5f,       0.5f      },
		{ 0.707107f,   0,          0.707107f,  0         },
		{ 0.5f,       -0.5f,       0.5f,      -0.5f      },

		{ 0,           1,          0,          0         },
		{ 0.707107f,   0.707107f,  0,          0         },
		{ 1,           0,          0,          0         },
		{ 0.707107f,  -0.707107f,  0,          0         },

		{ 0,           0.707107f,  0,         -0.707107f },
		{ 0.5f,        0.5f,      -0.5f,      -0.5f      },
		{ 0.707107f,   0,         -0.707107f,  0         },
		{ 0.5f,       -0.5f,      -0.5f,       0.5f      },

		{  0.707107f,  0,          0,          0.707107f },
		{  0.5f,      -0.5f,       0.5f,       0.5f      },
		{  0,         -0.707107f,  0.707107f,  0         },
		{ -0.5f,      -0.5f,       0.5f,      -0.5f      },

		{  0,          0.707107f,  0.707107f,  0         },
		{  0.5f,       0.5f,       0.5f,      -0.5f      },
		{  0.707107f,  0,          0,         -0.707107f },
		{  0.5f,      -0.5f,      -0.5f,      -0.5f      },
	};

	const base::Quaternion& quat = LuaUserdata::check<base::Quaternion>(L, 1);

	const base::Quaternion* best = &ORIENTATIONS.front();
	float bestDot = -1.0f;

	for (const base::Quaternion& candidate : ORIENTATIONS) {
		const float dot = std::abs(quat.dot(candidate));
		if (dot > bestDot) {
			bestDot = dot;
			best = &candidate;
		}
	}

	LuaUserdata::create<base::Quaternion>(L, *best);
	return 1;
}

// NOTE: In-game getUp is the local Y axis and getAt is the local Z axis. If this doesn't match the Quaternion class's convention, swap them here.

int scripting::WrapQuat::quat_getRight(lua_State* L) {
	LuaUserdata::create<base::Vector3>(L, LuaUserdata::check<base::Quaternion>(L, 1).getRight());
	return 1;
}

int scripting::WrapQuat::quat_getUp(lua_State* L) {
	LuaUserdata::create<base::Vector3>(L, LuaUserdata::check<base::Quaternion>(L, 1).getForward());
	return 1;
}

int scripting::WrapQuat::quat_getAt(lua_State* L) {
	LuaUserdata::create<base::Vector3>(L, LuaUserdata::check<base::Quaternion>(L, 1).getUp());
	return 1;
}


int scripting::WrapQuat::quat_mul(lua_State* L) {
	const base::Quaternion& left = LuaUserdata::check<base::Quaternion>(L, 1);
	if (LuaUserdata::test<base::Vector3>(L, 2)) {
		LuaUserdata::create<base::Vector3>(L, left * LuaUserdata::check<base::Vector3>(L, 2));
		return 1;
	}

	LuaUserdata::create<base::Quaternion>(L, left * LuaUserdata::check<base::Quaternion>(L, 2));
	return 1;
}

int scripting::WrapQuat::quat_eq(lua_State* L) {
	lua_pushboolean(L, LuaUserdata::check<base::Quaternion>(L, 1) == LuaUserdata::check<base::Quaternion>(L, 2));
	return 1;
}

int scripting::WrapQuat::quat_tostring(lua_State* L) {
	const base::Quaternion& quat = LuaUserdata::check<base::Quaternion>(L, 1);

	char buffer[128];
	std::snprintf(buffer, sizeof(buffer), "Quat( %g, %g, %g, %g )", quat.x, quat.y, quat.z, quat.w);

	lua_pushstring(L, buffer);
	return 1;
}

void scripting::WrapQuat::wrap(lua_State* L, UserdataRegistry& registry) {
	UserdataDefinition* definition = registry.createDefinition("Quat", 1001);
	definition->bind<base::Quaternion>();

	definition->addFloatField<base::Quaternion, &base::Quaternion::x>("x");
	definition->addFloatField<base::Quaternion, &base::Quaternion::y>("y");
	definition->addFloatField<base::Quaternion, &base::Quaternion::z>("z");
	definition->addFloatField<base::Quaternion, &base::Quaternion::w>("w");

	definition->addMethod("getRight", quat_getRight);
	definition->addMethod("getUp", quat_getUp);
	definition->addMethod("getAt", quat_getAt);
	definition->addMethod("inverse", quat_inverse);
	definition->addMethod("normalize", quat_normalize);
	definition->addMethod("safeNormalize", quat_safeNormalize);
	definition->addMethod("round90", quat_round90);

	definition->addMetamethod("__mul", quat_mul);
	definition->addMetamethod("__eq", quat_eq);
	definition->addMetamethod("__tostring", quat_tostring);

	static const luaL_Reg statics[] = {
		{ "new",          quat_new },
		{ "identity",     quat_identity },
		{ "angleAxis",    quat_angleAxis },
		{ "fromEuler",    quat_fromEuler },
		{ "lookRotation", quat_lookRotation },
		{ "slerp",        quat_slerp },

		{ "rotX90",    quat_fixedRotation<0,  1> },
		{ "rotNegX90", quat_fixedRotation<0, -1> },
		{ "rotX180",   quat_fixedRotation<0,  2> },
		{ "rotY90",    quat_fixedRotation<1,  1> },
		{ "rotNegY90", quat_fixedRotation<1, -1> },
		{ "rotY180",   quat_fixedRotation<1,  2> },
		{ "rotZ90",    quat_fixedRotation<2,  1> },
		{ "rotNegZ90", quat_fixedRotation<2, -1> },
		{ "rotZ180",   quat_fixedRotation<2,  2> },

		{nullptr, nullptr}
	};

	lua_newtable(L);
	luaL_register(L, nullptr, statics);
	lua_setfield(L, -2, "quat");
}

