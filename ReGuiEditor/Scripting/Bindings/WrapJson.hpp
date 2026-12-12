#pragma once

#include <Base/Json/JSONValue.hpp>
#include <string>
#include <LuaJIT/lua.h>

namespace scripting {
	class WrapJson final {
		template <typename... Args>
		static int raiseJsonError(lua_State* L, const std::string& error, Args&&... args);
		static bool stringifyJson(lua_State* L, int index, bool pretty, std::string& output, std::string& error);
		static int sm_json_fileExists(lua_State* L);
		static int sm_json_open(lua_State* L);
		static int sm_json_parseJsonString(lua_State* L);
		static int sm_json_writeJsonString(lua_State* L);
		static int sm_json_save(lua_State* L);
	public:
		static void pushJson(lua_State* L, const base::JSONValue& value);
		static bool toJson(lua_State* L, int index, base::JSONValue& output, std::string& error);
		static void wrap(lua_State* L);
	};
}
