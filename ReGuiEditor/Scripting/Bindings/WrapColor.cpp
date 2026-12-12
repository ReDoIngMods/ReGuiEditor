#include "WrapColor.hpp"

#include <Scripting/LuaRuntime.hpp>

#include <Scripting/LuaUserdata.hpp>

#include <Render/Common/Color.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

rend::Color& scripting::WrapColor::checkColor(lua_State* L, int index) {
	return LuaUserdata::check<rend::Color>(L, index);
}

float scripting::WrapColor::checkFloat(lua_State* L, int index) {
	return static_cast<float>(luaL_checknumber(L, index));
}

int scripting::WrapColor::pushColor(lua_State* L, const rend::Color& value) {
	LuaUserdata::create<rend::Color>(L, value);
	return 1;
}

rend::Color scripting::WrapColor::fromRgba(uint32_t value) {
	return {
		((value >> 24) & 0xFF) / 255.0f,
		((value >> 16) & 0xFF) / 255.0f,
		((value >>  8) & 0xFF) / 255.0f,
		( value        & 0xFF) / 255.0f
	};
}

bool scripting::WrapColor::parseHex(const char* text, rend::Color& output) {
	if (*text == '#')
		++text;

	const size_t length = std::strlen(text);
	if (length != 6 && length != 8)
		return false;

	uint32_t value = 0;
	for (size_t index = 0; index < length; ++index) {
		const char character = text[index];

		uint32_t digit = 0;
		if (character >= '0' && character <= '9')
			digit = character - '0';
		else if (character >= 'a' && character <= 'f')
			digit = character - 'a' + 10;
		else if (character >= 'A' && character <= 'F')
			digit = character - 'A' + 10;
		else
			return false;

		value = (value << 4) | digit;
	}

	if (length == 6)
		value = (value << 8) | 0xFF;

	output = fromRgba(value);
	return true;
}

uint8_t scripting::WrapColor::toByte(float channel) {
	return static_cast<uint8_t>(std::lround(std::clamp(channel, 0.0f, 1.0f) * 255.0f));
}

int scripting::WrapColor::color_new(lua_State* L) {
	const int argumentCount = lua_gettop(L);

	if (argumentCount == 1 && LuaUserdata::test<rend::Color>(L, 1))
		return pushColor(L, checkColor(L, 1));

	if (argumentCount == 1 && lua_type(L, 1) == LUA_TSTRING) {
		rend::Color color;
		if (!parseHex(lua_tostring(L, 1), color))
			return luaL_error(L, "invalid hex color '%s'", lua_tostring(L, 1));

		return pushColor(L, color);
	}

	if (argumentCount == 1)
		return pushColor(L, fromRgba(static_cast<uint32_t>(static_cast<uint64_t>(luaL_checknumber(L, 1)))));

	if (argumentCount != 3 && argumentCount != 4)
		return luaL_error(L, "sm.color.new expects 1, 3 or 4 arguments");

	return pushColor(L, { checkFloat(L, 1), checkFloat(L, 2), checkFloat(L, 3), argumentCount == 4 ? checkFloat(L, 4) : 1.0f });
}

int scripting::WrapColor::color_lerp(lua_State* L) {
	const rend::Color& a = checkColor(L, 1);
	const rend::Color& b = checkColor(L, 2);
	const float t = checkFloat(L, 3);

	return pushColor(L, { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t });
}

uint32_t scripting::WrapColor::toRgba(const rend::Color& color) {
	return (static_cast<uint32_t>(toByte(color.r)) << 24) | (static_cast<uint32_t>(toByte(color.g)) << 16) | (static_cast<uint32_t>(toByte(color.b)) << 8) | toByte(color.a);
}

int scripting::WrapColor::color_getHexStr(lua_State* L) {
	char buffer[9];
	std::snprintf(buffer, sizeof(buffer), "%08x", toRgba(checkColor(L, 1)));

	lua_pushstring(L, buffer);
	return 1;
}

int scripting::WrapColor::color_getUintRgba(lua_State* L) {
	lua_pushnumber(L, static_cast<lua_Number>(toRgba(checkColor(L, 1))));
	return 1;
}

int scripting::WrapColor::color_getGuiColorStr(lua_State* L) {
	char buffer[16];
	std::snprintf(buffer, sizeof(buffer), "#%08x", toRgba(checkColor(L, 1)));

	lua_pushstring(L, buffer);
	return 1;
}

int scripting::WrapColor::color_add(lua_State* L) {return pushColor(L, checkColor(L, 1) + checkColor(L, 2)); }
int scripting::WrapColor::color_sub(lua_State* L) { return pushColor(L, checkColor(L, 1) - checkColor(L, 2)); }

int scripting::WrapColor::color_mul(lua_State* L) {
	if (lua_isnumber(L, 1)) return pushColor(L, checkColor(L, 2) * checkFloat(L, 1));
	if (lua_isnumber(L, 2)) return pushColor(L, checkColor(L, 1) * checkFloat(L, 2));

	return pushColor(L, checkColor(L, 1) * checkColor(L, 2));
}

int scripting::WrapColor::color_div(lua_State* L) {
	if (lua_isnumber(L, 2))
		return pushColor(L, checkColor(L, 1) / checkFloat(L, 2));
	else
		return pushColor(L, checkColor(L, 1) / checkColor(L, 2));
}

int scripting::WrapColor::color_eq(lua_State* L) {
	lua_pushboolean(L, checkColor(L, 1) == checkColor(L, 2));
	return 1;
}

int scripting::WrapColor::color_tostring(lua_State* L) {
	const rend::Color& color = checkColor(L, 1);

	char buffer[128];
	std::snprintf(buffer, sizeof(buffer), "Color( %g, %g, %g, %g )", color.r, color.g, color.b, color.a);

	lua_pushstring(L, buffer);
	return 1;
}

void scripting::WrapColor::wrap(lua_State* L, UserdataRegistry& registry) {
	static const luaL_Reg methods[] = {
		{"getHexStr",      color_getHexStr},
		{"getUintRgba",    color_getUintRgba},
		{"getGuiColorStr", color_getGuiColorStr},

		{nullptr, nullptr}
	};

	static const luaL_Reg statics[] = {
		{"new",  color_new},
		{"lerp", color_lerp},

		{nullptr, nullptr}
	};

	UserdataDefinition* definition = registry.createDefinition("Color", 1002);
	definition->bind<rend::Color>();

	definition->addFloatField<rend::Color, &rend::Color::r>("r");
	definition->addFloatField<rend::Color, &rend::Color::g>("g");
	definition->addFloatField<rend::Color, &rend::Color::b>("b");
	definition->addFloatField<rend::Color, &rend::Color::a>("a");

	for (const luaL_Reg* method = methods; method->name; ++method)
		definition->addMethod(method->name, method->func);

	definition->addMetamethod("__add", color_add);
	definition->addMetamethod("__sub", color_sub);
	definition->addMetamethod("__mul", color_mul);
	definition->addMetamethod("__div", color_div);
	definition->addMetamethod("__eq", color_eq);
	definition->addMetamethod("__tostring", color_tostring);

	lua_newtable(L);
	luaL_register(L, nullptr, statics);
	lua_setfield(L, -2, "color");
}

