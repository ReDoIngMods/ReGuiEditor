#pragma once
#include "LuaClassInstance.hpp"
#include "LuaUserdata.hpp"
#include "LuaUtil.hpp"
#include "LuaVm.hpp"

#include <Base/Signal/Signal.hpp>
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

namespace platform {
	class Config;
	class UgcCatalog;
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
			// The mods the editor knows; the ones that are addons are loaded after sm.regui.
			const platform::UgcCatalog& ugc;
			// Which addons are turned off is kept here.
			platform::Config& config;
		};

		// A mod that has a reguieditor.config.json.
		struct AddonInfo {
			base::Uuid id;
			std::string name;
			bool enabled = true;  // What the user chose. An enabled addon that failed to load has an error.
			bool loaded = false;
			std::string error;
		};
	private:
		Deps deps_;
		ScriptEnvironment environment_;

		lua_State* state_ = nullptr;
		UserdataRegistry userdataRegistry_;
		std::vector<std::unique_ptr<LuaVm>> luaVirtualMachines_;
		LuaClassInstance* loader_ = nullptr;
		struct Addon {
			base::Uuid id;
			std::string name;
			std::string error;
			LuaClassInstance* instance = nullptr; // Null while the addon is off or failed to load.
		};

		// Every addon of the mod list. The ones that are loaded run after the loader, in this order.
		std::vector<Addon> addons_;

		LuaVm* createVM(const base::Uuid& modLocalId);
		LuaClassInstance* loadMod(const base::Uuid& modLocalId);
		void findAddons();
		// The skins and fonts of the mod's widget sets (`resourceList`), which its widgets can then use.
		void loadModResources(const base::Uuid& modLocalId);
		[[nodiscard]] std::string getModName(const base::Uuid& modLocalId) const;
		void loadAddon(Addon& addon);
		[[nodiscard]] bool unloadAddon(Addon& addon, std::string& error);
		[[nodiscard]] bool isAddonDisabled(const base::Uuid& id) const;
		bool openState();
	public:
		explicit LuaRuntime(Deps deps) : deps_(deps), environment_{ deps.fileSystem, deps.gameGui, *this, deps.api } {}
		~LuaRuntime();

		LuaRuntime(const LuaRuntime&) = delete;
		LuaRuntime& operator=(const LuaRuntime&) = delete;

		[[nodiscard]] bool initialize();
		void shutdown();

		// Pending GUI events, VM updates, then the update of the loader and of every addon that has one.
		void fixedUpdate(float deltaTime);

		// Called many times a second (about every 8 ms), with the real time since the last call: for what has to move smoothly, like a video.
		void frameUpdate(float deltaTime);
		// The tick of the loader and of every addon that has one; called once per rendered frame.
		void tick();

		// Called after an addon was turned on or off, so what lists its widgets can be filled again.
		base::Signal<> onAddonsChanged;

		[[nodiscard]] std::vector<AddonInfo> getAddons() const;

		// Turns an addon on or off, and remembers it. Turning one off runs its `shutdown`, forgets its widget classes and ends its VM. That is refused with
		// the reason in `error` while the open layout has its widgets or the classes of another mod inherit from them. False too when an addon fails to load.
		[[nodiscard]] bool setAddonEnabled(const base::Uuid& id, bool enabled, std::string& error);

		[[nodiscard]] UserdataRegistry& getUserdataRegistry() { return this->userdataRegistry_; }
		[[nodiscard]] LuaClassInstance* getLoader() const { return this->loader_; }

		// Runs Lua in the ReGui VM, the one the editor's scripts live in. Results and errors go to the log.
		bool runString(const std::string& code);
		bool runFile(const std::filesystem::path& virtualPath);

		// The mods that run scripts: sm.regui first, then the addons.
		[[nodiscard]] std::vector<base::Uuid> getActiveModUuids() const;

		[[nodiscard]] LuaVm* getVM(const base::Uuid& modLocalId) const;
		[[nodiscard]] LuaVm* getReGuiVM() const { return this->loader_ ? &this->loader_->getVM() : nullptr; }
	};
}
