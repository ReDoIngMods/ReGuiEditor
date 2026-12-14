#pragma once
#include "LuaClassInstance.hpp"
#include "LuaUserdata.hpp"
#include "LuaUtil.hpp"
#include "LuaVm.hpp"

#include <Base/Uuid/Uuid.hpp>

#include <LuaJIT/lua.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace base {
	class HotReloadManager;
}

namespace platform {
	class FileSystem;
}

namespace gamegui {
	class GameGui;
}

namespace scripting {
	class ApiRegistry;

	class LuaRuntime final {
	public:
		struct Deps {
			platform::FileSystem& fileSystem;
			gamegui::GameGui& gameGui;
			base::HotReloadManager& hotReload;
			ApiRegistry& api;
		};
	private:
		Deps deps_;
		ScriptEnvironment environment_;

		lua_State* state_ = nullptr;
		UserdataRegistry userdataRegistry_;
		std::vector<std::unique_ptr<LuaVm>> luaVirtualMachines_;
		LuaClassInstance* loader_ = nullptr;

		LuaVm* createVM(const base::Uuid& modLocalId);
		LuaClassInstance* loadMod(const base::Uuid& modLocalId);
		bool openState();
	public:
		explicit LuaRuntime(Deps deps) : deps_(deps), environment_{ deps.fileSystem, deps.gameGui, *this, deps.api } {}
		~LuaRuntime();

		LuaRuntime(const LuaRuntime&) = delete;
		LuaRuntime& operator=(const LuaRuntime&) = delete;

		[[nodiscard]] bool initialize();
		void shutdown();

		// Pending GUI events, VM updates, then the loader's update.
		void fixedUpdate(float deltaTime);
		// The loader's tick; called once per rendered frame.
		void tick();

		[[nodiscard]] UserdataRegistry& getUserdataRegistry() { return this->userdataRegistry_; }
		[[nodiscard]] LuaClassInstance* getLoader() const { return this->loader_; }

		// Runs Lua in the ReGui VM, the one the editor's scripts live in. Results and errors go to the log.
		bool runString(const std::string& code);
		bool runFile(const std::filesystem::path& virtualPath);

		[[nodiscard]] LuaVm* getVM(const base::Uuid& modLocalId) const;
		[[nodiscard]] LuaVm* getReGuiVM() const { return this->loader_ ? &this->loader_->getVM() : nullptr; }
	};
}
