#pragma once
#include <Base/Uuid/Uuid.hpp>

#include <LuaJIT/lua.h>

#include <concepts>
#include <optional>
#include <string>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	class GameGui;
}

namespace scripting {
	class ApiRegistry;
	class LuaRuntime;
	class LuaVm;

	// What the Lua bindings need from the host. Owned by the LuaRuntime; reachable through the Lua registry.
	struct ScriptEnvironment {
		platform::FileSystem& fileSystem;
		gamegui::GameGui& gameGui;
		LuaRuntime& runtime;
		ApiRegistry& api;
	};

	void setEnvironment(lua_State* L, ScriptEnvironment& environment);
	[[nodiscard]] const ScriptEnvironment& getEnvironment(lua_State* L);

	namespace LuaUtils {
		[[nodiscard]] std::string argsToString(lua_State* L);
		[[nodiscard]] bool joinRelativePath(const std::string& baseFile, const std::string& relativePath, std::string& output);
		[[nodiscard]] bool getCallerPath(lua_State* L, std::string& output);

		[[nodiscard]] std::string resolveContentData(const std::string& path, const base::Uuid& modLocalId);
		[[nodiscard]] std::string resolveContentData(lua_State* L, const std::string& path);

		[[nodiscard]] LuaVm* getLuaVM(lua_State* L);
		void setLuaVM(lua_State* L, LuaVm* vm);

		void dumpStack(lua_State* L);

		// Pushes a value as an argument of a Lua call, see LuaClassInstance::call.
		void pushArgument(lua_State* L, const base::Uuid& value);
		void pushArgument(lua_State* L, const std::string& value);
		void pushArgument(lua_State* L, double value);

		// A callable that takes the Lua state pushes whatever it likes.
		template <typename Pusher> requires std::invocable<const Pusher&, lua_State*>
		void pushArgument(lua_State* L, const Pusher& pusher) {
			pusher(L);
		}

		// The Uuid at `index`, or empty if there is something else.
		[[nodiscard]] std::optional<base::Uuid> readUuid(lua_State* L, int index);
	}
}
