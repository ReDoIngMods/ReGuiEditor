#pragma once
#include "LuaClassInstance.hpp"
#include "LuaError.hpp"
#include "LuaScriptWatcher.hpp"
#include "LuaUtil.hpp"

#include <Base/HotReload/HotReloadable.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <memory>
#include <string>
#include <vector>

namespace base {
	class HotReloadManager;
}

namespace platform {
	class FileSystem;
}

namespace scripting {
	// One mod's sandbox inside the shared lua_State: an environment table plus the classes created from its scripts.
	class LuaVm final : public base::HotReloadable {
		lua_State* state_ = nullptr;
		base::Uuid modLocalId_;
		std::string envKey_;
		std::vector<std::unique_ptr<LuaClassInstance>> classInstances_;
		bool initialized_ = false;

		int errorHandlerRef_ = LUA_NOREF;

		platform::FileSystem& fileSystem_;
		LuaScriptWatcher scriptWatcher_;
		LuaError pendingError_;

		void createEnvironment();
		void destroyEnvironment();

		void reportLoadError();
		void reportError(const LuaError& error);

		static int errorHandler(lua_State* L);
	public:
		LuaVm(lua_State* state, const base::Uuid& modLocalId, platform::FileSystem& fileSystem, base::HotReloadManager& hotReload);
		~LuaVm() override {
			this->unregister();
			this->cleanup();
		}

		LuaVm(const LuaVm&) = delete;
		LuaVm& operator=(const LuaVm&) = delete;

		[[nodiscard]] bool initialize();
		[[nodiscard]] LuaClassInstance* loadClass(LuaClassType type, const std::string& scriptPath, const std::string& className);
		void cleanup();

		// Hot reload: a script this VM ran changed on disk; run it again and refresh the classes made from it.
		[[nodiscard]] bool hasSourceChanged() const override { return this->scriptWatcher_.hasChanges(); }
		void reload() override;
		[[nodiscard]] std::string getName() const override { return "Lua scripts"; }

		[[nodiscard]] lua_State* getState() const { return this->state_; }
		[[nodiscard]] bool isInitialized() const { return this->initialized_; }
		[[nodiscard]] const base::Uuid& getModLocalId() const { return this->modLocalId_; }

		[[nodiscard]] int loadFile(const std::string& path);
		[[nodiscard]] bool doFile(const std::string& path);

		// Runs source text in this VM. With `logResults` it behaves like a console: an expression's values are logged,
		// and anything that is not an expression runs as statements. Errors are logged either way.
		[[nodiscard]] bool doString(const std::string& code, const std::string& chunkName, bool logResults);

		[[nodiscard]] bool getField(const std::string& fieldName);
		[[nodiscard]] bool protectedCall(int argCount, int resultCount);
		[[nodiscard]] bool callFunction(const std::string& functionName, int argCount, int resultCount);
	};
}
