#include "LuaUtil.hpp"

#include "LuaUserdata.hpp"
#include "LuaVm.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Base/Uuid/Uuid.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>


constexpr const char* VM_REGSITRY_KEY = "VMPtr";
constexpr const char* ENVIRONMENT_REGISTRY_KEY = "rge.environment";
constexpr std::string_view CONTENT_DATA_PREFIX = "$CONTENT_DATA";

static std::string pushAsString(lua_State* L, int index) {
	if (lua_isuserdata(L, index) && luaL_getmetafield(L, index, "__tostring")) {
		if (lua_type(L, -1) == LUA_TSTRING)
			return lua_tostring(L, -1);

		lua_pop(L, 1);
	}

	lua_getglobal(L, "tostring");
	lua_pushvalue(L, index);
	lua_call(L, 1, 1);

	const char* text = lua_tostring(L, -1);
	if (text)
		return text;

	return lua_typename(L, lua_type(L, index));
}

std::string scripting::LuaUtils::argsToString(lua_State* L) {
	std::string output;

	for (int index = 1, top = lua_gettop(L); index <= top; ++index) {
		if (index > 1)
			output += ' ';

		output += pushAsString(L, index);
		lua_pop(L, 1);
	}

	return output;
}

static void splitPath(const std::string& path, std::vector<std::string>& segments) {
	size_t start = 0;
	while (start < path.size()) {
		size_t end = path.find_first_of("/\\", start);
		if (end == std::string::npos)
			end = path.size();

		if (end > start)
			segments.push_back(path.substr(start, end - start));

		start = end + 1;
	}
}

bool scripting::LuaUtils::joinRelativePath(const std::string& baseFile, const std::string& relativePath, std::string& output) {
	std::vector<std::string> segments;
	splitPath(baseFile, segments);

	if (segments.size() < 2 || segments.front().front() != '$')
		return false;

	segments.pop_back();

	std::vector<std::string> relativeSegments;
	splitPath(relativePath, relativeSegments);

	for (std::string& segment : relativeSegments) {
		if (segment == ".")
			continue;

		if (segment == "..") {
			if (segments.size() == 1)
				return false;

			segments.pop_back();
			continue;
		}

		segments.push_back(std::move(segment));
	}

	output = segments.front();
	for (size_t index = 1; index < segments.size(); ++index)
		output += '/' + segments[index];

	return true;
}

bool scripting::LuaUtils::getCallerPath(lua_State* L, std::string& output) {
	lua_Debug debugInfo;
	for (int level = 1; lua_getstack(L, level, &debugInfo); ++level) {
		lua_getinfo(L, "S", &debugInfo);

		if (debugInfo.source && debugInfo.source[0] == '@') {
			output.assign(debugInfo.source + 1);
			return true;
		}
	}

	return false;
}

std::string scripting::LuaUtils::resolveContentData(const std::string& path, const base::Uuid& modLocalId) {
	if (!path.starts_with(CONTENT_DATA_PREFIX))
		return path;

	return "$CONTENT_" + modLocalId.toString() + path.substr(CONTENT_DATA_PREFIX.size());
}

std::string scripting::LuaUtils::resolveContentData(lua_State* L, const std::string& path) {
	const LuaVm* luaVM = LuaUtils::getLuaVM(L);
	if (!luaVM)
		return path;

	return resolveContentData(path, luaVM->getModLocalId());
}

scripting::LuaVm* scripting::LuaUtils::getLuaVM(lua_State* L) {
	lua_getfield(L, LUA_REGISTRYINDEX, VM_REGSITRY_KEY);
	LuaVm* vm = static_cast<LuaVm*>(lua_touserdata(L, -1));
	lua_pop(L, 1);

	return vm;
}

void scripting::LuaUtils::setLuaVM(lua_State* L, LuaVm* vm) {
	lua_pushlightuserdata(L, vm);
	lua_setfield(L, LUA_REGISTRYINDEX, VM_REGSITRY_KEY);
}

void scripting::setEnvironment(lua_State* L, scripting::ScriptEnvironment& environment) {
	lua_pushlightuserdata(L, &environment);
	lua_setfield(L, LUA_REGISTRYINDEX, ENVIRONMENT_REGISTRY_KEY);
}

const scripting::ScriptEnvironment& scripting::getEnvironment(lua_State* L) {
	lua_getfield(L, LUA_REGISTRYINDEX, ENVIRONMENT_REGISTRY_KEY);
	const scripting::ScriptEnvironment* environment = static_cast<const scripting::ScriptEnvironment*>(lua_touserdata(L, -1));
	lua_pop(L, 1);

	return *environment;
}

void scripting::LuaUtils::dumpStack(lua_State* L) {
	LOG_WARNING(CATEGORY_LUA, "--- LUA STACK DUMP ---");
	for (int index = 1, top = lua_gettop(L); index <= top; ++index) {
		switch (lua_type(L, index)) {
		case LUA_TSTRING:
			LOG_WARNING(CATEGORY_LUA, "[{}]: {}", index, lua_tostring(L, index));
			break;
		case LUA_TNUMBER:
			LOG_WARNING(CATEGORY_LUA, "[{}]: {}", index, lua_tonumber(L, index));
			break;
		case LUA_TBOOLEAN:
			LOG_WARNING(CATEGORY_LUA, "[{}]: {}", index, lua_toboolean(L, index) ? "true" : "false");
			break;
		default:
			LOG_WARNING(CATEGORY_LUA, "[{}]: {}", index, luaL_typename(L, index));
			break;
		}
	}
}

void scripting::LuaUtils::pushArgument(lua_State* L, const base::Uuid& value) {
	LuaUserdata::create<base::Uuid>(L, value);
}

void scripting::LuaUtils::pushArgument(lua_State* L, const std::string& value) {
	lua_pushlstring(L, value.data(), value.size());
}

void scripting::LuaUtils::pushArgument(lua_State* L, double value) {
	lua_pushnumber(L, value);
}

std::optional<base::Uuid> scripting::LuaUtils::readUuid(lua_State* L, int index) {
	const base::Uuid* uuid = LuaUserdata::test<base::Uuid>(L, index);
	return uuid ? std::optional<base::Uuid>(*uuid) : std::nullopt;
}
