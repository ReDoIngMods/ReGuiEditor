#include "LuaRuntime.hpp"

#include "LuaClassInstance.hpp"
#include "Api/ApiRegistry.hpp"
#include "LuaUtil.hpp"
#include "LuaVm.hpp"

#include "Bindings/WrapGlobal.hpp"
#include "Bindings/WrapReGuiEditor.hpp"
#include "Bindings/WrapSm.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>


#include <Base/Uuid/Uuid.hpp>

#include <Base/Json/JSONValue.hpp>

#include <Platform/Config/Config.hpp>
#include <Platform/FileSystem/FileSystem.hpp>
#include <Platform/Steam/UgcCatalog.hpp>
#include <GameGui/GameGui.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>
#include <LuaJIT/lualib.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>


const base::Uuid MOD_LOCAL_ID = *base::Uuid::fromString("0e0779e3-a4ae-46c7-89db-1596a935180d");

constexpr const char* ENV_SCRIPT_PATH = "$RGE_DATA/Scripts/EnvVars.lua";
constexpr const char* MOD_CONFIG_PATH = "$CONTENT_DATA/reguieditor.config.json";
constexpr int MOD_CONFIG_VERSION = 1;

static int luaPanic(lua_State* L) {
	const char* message = lua_tostring(L, 1);
	LOG_ERROR(CATEGORY_LUA, "PANIC: {}", message ? message : "unknown error");

	scripting::LuaUtils::dumpStack(L);
	return 0;
}

static bool defineEnvironment(lua_State* L, platform::FileSystem& fileSystem) {
	std::string content;
	if (!fileSystem.readTextFile(ENV_SCRIPT_PATH, content)) {
		LOG_ERROR(CATEGORY_LUA, "Failed to read {}.", ENV_SCRIPT_PATH);
		return false;
	}

	if (luaL_loadbufferx(L, content.data(), content.size(), ENV_SCRIPT_PATH, "t") != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) {
		const char* message = lua_tostring(L, -1);
		LOG_ERROR(CATEGORY_LUA, "{}", message ? message : "unknown error");

		lua_pop(L, 1);
		return false;
	}

	lua_getglobal(L, "unsafe_env");
	const bool defined = lua_istable(L, -1);
	lua_pop(L, 1);

	if (!defined)
		LOG_ERROR(CATEGORY_LUA, "{} did not define the 'unsafe_env' table.", ENV_SCRIPT_PATH);

	return defined;
}

bool scripting::LuaRuntime::openState() {

	lua_State* L = luaL_newstate();
	if (!L) {
		LOG_ERROR(CATEGORY_LUA, "Failed to create the Lua state.");
		return false;
	}

	lua_atpanic(L, luaPanic);

	constexpr auto libraries = std::to_array<std::pair<const char*, lua_CFunction>>({
		{ "",              luaopen_base },
		{ LUA_LOADLIBNAME, luaopen_package },
		{ LUA_TABLIBNAME,  luaopen_table },
		{ LUA_IOLIBNAME,   luaopen_io },
		{ LUA_OSLIBNAME,   luaopen_os },
		{ LUA_STRLIBNAME,  luaopen_string },
		{ LUA_MATHLIBNAME, luaopen_math },
		{ LUA_DBLIBNAME,   luaopen_debug },
		{ LUA_BITLIBNAME,  luaopen_bit },
		{ LUA_JITLIBNAME,  luaopen_jit }, // Without this there is no JIT compilation.
		{ LUA_FFILIBNAME,  luaopen_ffi }
	});

	for (const auto& [name, openFunc] : libraries) {
		lua_pushcfunction(L, openFunc);
		lua_pushstring(L, name);
		lua_call(L, 1, 0);
	}

	setEnvironment(L, this->environment_);

	WrapGlobal::wrap(L);
	WrapSm::wrap(L);

	lua_newtable(L);
	lua_pushstring(L, EDITOR_VERSION);
	lua_setfield(L, -2, "version");
	lua_setglobal(L, "reguieditor");
	WrapReGuiEditor::wrap(L);

	this->userdataRegistry_.registerAll(L);

	if (!defineEnvironment(L, this->deps_.fileSystem)) {
		lua_close(L);
		return false;
	}

	this->state_ = L;
	return true;
}

scripting::LuaRuntime::~LuaRuntime() {
	this->shutdown();
}

bool scripting::LuaRuntime::initialize() {
	if (!this->openState())
		return false;

	LuaClassInstance* loader = this->loadMod(MOD_LOCAL_ID);
	if (!loader || loader->getType() != LuaClassType::Loader) {
		LOG_ERROR(CATEGORY_LUA, "The sm.regui mod must provide a Loader class; Lua scripting is disabled.");
		return true;
	}

	this->loader_ = loader;
	this->findAddons();
	return true;
}

// Every mod with a reguieditor.config.json is an addon. The ones the user left on get their own VM, now that sm.regui is loaded. A broken addon is logged and left out.
void scripting::LuaRuntime::findAddons() {
	for (const std::shared_ptr<platform::UgcMod>& mod : this->deps_.ugc.getMods()) {
		const base::Uuid& modLocalId = mod->getLocalId();
		if (modLocalId == MOD_LOCAL_ID || this->getVM(modLocalId))
			continue;

		const std::optional<std::filesystem::path> configPath = this->deps_.fileSystem.resolve(scripting::LuaUtils::resolveContentData(MOD_CONFIG_PATH, modLocalId));
		std::error_code error;
		if (!configPath || !std::filesystem::exists(*configPath, error))
			continue;

		Addon& addon = this->addons_.emplace_back();
		addon.id = modLocalId;
		addon.name = mod->getName();

		if (!this->isAddonDisabled(modLocalId))
			this->loadAddon(addon);
	}
}

bool scripting::LuaRuntime::isAddonDisabled(const base::Uuid& id) const {
	const std::vector<std::string>& disabled = this->deps_.config.get().disabledAddons;
	return std::ranges::find(disabled, id.toString()) != disabled.end();
}

void scripting::LuaRuntime::loadAddon(Addon& addon) {
	addon.error.clear();
	addon.instance = this->loadMod(addon.id);
	if (!addon.instance) {
		addon.error = "It failed to load. The output has the reason.";
		return;
	}

	LOG_INFO(CATEGORY_LUA, "Loaded the addon {} ({}).", addon.name, addon.id.toString());
}

bool scripting::LuaRuntime::unloadAddon(Addon& addon, std::string& error) {
	if (!addon.instance)
		return true;

	const std::string id = addon.id.toString();

	if (this->loader_) {
		std::string reason;
		(void)this->loader_->call("getAddonBlocker", [&](lua_State* L, int index) -> void {
			if (lua_isstring(L, index))
				reason = lua_tostring(L, index);
		}, id);

		if (!reason.empty()) {
			error = reason;
			return false;
		}
	}

	if (addon.instance->hasMethod("shutdown"))
		(void)addon.instance->callVoid("shutdown");

	if (this->loader_)
		(void)this->loader_->callVoid("unloadAddon", id);

	this->deps_.gameGui.getResources().unload(this->getModName(addon.id));

	addon.instance = nullptr;
	std::erase_if(this->luaVirtualMachines_, [&](const std::unique_ptr<LuaVm>& vm) -> bool { return vm->getModLocalId() == addon.id; });

	LOG_INFO(CATEGORY_LUA, "Turned off the addon {} ({}).", addon.name, id);
	return true;
}

std::vector<scripting::LuaRuntime::AddonInfo> scripting::LuaRuntime::getAddons() const {
	std::vector<AddonInfo> infos;
	for (const Addon& addon : this->addons_)
		infos.push_back(AddonInfo{ addon.id, addon.name, !this->isAddonDisabled(addon.id), addon.instance != nullptr, addon.error });

	return infos;
}

bool scripting::LuaRuntime::setAddonEnabled(const base::Uuid& id, bool enabled, std::string& error) {
	const auto found = std::ranges::find(this->addons_, id, &Addon::id);
	if (found == this->addons_.end()) {
		error = "There is no addon with that id.";
		return false;
	}

	Addon& addon = *found;
	std::vector<std::string>& disabled = this->deps_.config.edit().disabledAddons;
	const std::string text = id.toString();

	if (enabled) {
		std::erase(disabled, text);
		if (!addon.instance)
			this->loadAddon(addon);
	} else {
		if (!this->unloadAddon(addon, error))
			return false;

		if (std::ranges::find(disabled, text) == disabled.end())
			disabled.push_back(text);
	}

	(void)this->deps_.config.save();
	this->onAddonsChanged.emit();

	if (enabled && !addon.instance) {
		error = addon.error;
		return false;
	}

	return true;
}

void scripting::LuaRuntime::shutdown() {
	this->addons_.clear();
	this->loader_ = nullptr;
	this->luaVirtualMachines_.clear();

	if (this->state_) {
		lua_close(this->state_);
		this->state_ = nullptr;
	}
}

scripting::LuaVm* scripting::LuaRuntime::createVM(const base::Uuid& modLocalId) {
	if (this->getVM(modLocalId)) {
		LOG_WARNING(CATEGORY_LUA, "The Lua VM of mod {} already exists.", modLocalId.toString());
		return nullptr;
	}

	auto luaVM = std::make_unique<LuaVm>(this->state_, modLocalId, this->deps_.fileSystem, this->deps_.hotReload);
	if (!luaVM->initialize()) {
		LOG_ERROR(CATEGORY_LUA, "Failed to initialize the Lua VM of mod {}.", modLocalId.toString());
		return nullptr;
	}

	this->luaVirtualMachines_.push_back(std::move(luaVM));
	return this->luaVirtualMachines_.back().get();
}

std::vector<base::Uuid> scripting::LuaRuntime::getActiveModUuids() const {
	std::vector<base::Uuid> uuids;
	uuids.reserve(this->luaVirtualMachines_.size());
	for (const std::unique_ptr<LuaVm>& luaVm : this->luaVirtualMachines_)
		uuids.push_back(luaVm->getModLocalId());

	return uuids;
}

scripting::LuaVm* scripting::LuaRuntime::getVM(const base::Uuid& modLocalId) const {
	const auto iterator = std::find_if(this->luaVirtualMachines_.begin(), this->luaVirtualMachines_.end(), [&](const std::unique_ptr<LuaVm>& luaVm) -> bool {
		return luaVm->getModLocalId() == modLocalId;
	});

	if (iterator != this->luaVirtualMachines_.end())
		return iterator->get();

	return nullptr;
}

scripting::LuaClassInstance* scripting::LuaRuntime::loadMod(const base::Uuid& modLocalId) {

	const std::string mod = modLocalId.toString();

	base::JSONValue config;
	if (!this->deps_.fileSystem.readJsonFile(scripting::LuaUtils::resolveContentData(MOD_CONFIG_PATH, modLocalId), config)) {
		LOG_ERROR(CATEGORY_LUA, "Failed to read the config of mod {}.", mod);
		return nullptr;
	}

	const std::string* typeName = config["type"].get<std::string>();
	const std::string* scriptFile = config["script"]["filename"].get<std::string>();
	const std::string* className = config["script"]["classname"].get<std::string>();
	if (config["version"].getOr(0) != MOD_CONFIG_VERSION || !typeName || !scriptFile || !className || (*typeName != "Loader" && *typeName != "Addon")) {
		LOG_ERROR(CATEGORY_LUA, "The config of mod {} is invalid.", mod);
		return nullptr;
	}

	const LuaClassType type = *typeName == "Loader" ? LuaClassType::Loader : LuaClassType::Addon;
	if (type == LuaClassType::Loader && modLocalId != MOD_LOCAL_ID) {
		LOG_ERROR(CATEGORY_LUA, "Mod {} cannot use the Loader type; it is reserved for sm.regui.", mod);
		return nullptr;
	}

	LuaVm* luaVM = this->createVM(modLocalId);
	if (!luaVM)
		return nullptr;

	// An addon's types, widget classes and descriptions are in the widget database of the mod, so the addon's script has nothing to load.
	if (type == LuaClassType::Addon && !luaVM->doString("sm.regui.loadWidgetDatabase()", "=widgetdb", false)) {
		LOG_ERROR(CATEGORY_LUA, "Failed to load the widget database of mod {}.", mod);

		this->luaVirtualMachines_.pop_back();
		return nullptr;
	}

	LuaClassInstance* classInstance = luaVM->loadClass(type, *scriptFile, *className);
	if (!classInstance) {
		LOG_ERROR(CATEGORY_LUA, "Failed to load class {} of mod {}.", *className, mod);

		this->luaVirtualMachines_.pop_back();
		return nullptr;
	}

	this->loadModResources(modLocalId);
	return classInstance;
}

std::string scripting::LuaRuntime::getModName(const base::Uuid& modLocalId) const {
	for (const std::shared_ptr<platform::UgcMod>& mod : this->deps_.ugc.getMods()) {
		if (mod->getLocalId() == modLocalId)
			return mod->getName();
	}

	return modLocalId.toString();
}

void scripting::LuaRuntime::loadModResources(const base::Uuid& modLocalId) {
	// The widget database lists widget sets; a set may name resource files next to its types and widgets.
	constexpr const char* DATABASE_PATH = "$CONTENT_DATA/ReGui/Widgets/Database/widgets.widgetdb";

	base::JSONValue database;
	if (!this->deps_.fileSystem.readJsonFile(scripting::LuaUtils::resolveContentData(DATABASE_PATH, modLocalId), database))
		return;

	const auto readList = [](const base::JSONValue& value, std::vector<std::string>& output) -> void {
		base::JSONArray list;
		if (!value.get(list))
			return;

		for (const base::JSONValue& entry : list) {
			if (const std::string* text = entry.get<std::string>())
				output.push_back(*text);
		}
	};

	std::vector<std::string> sets;
	readList(database["widgetSetList"], sets);

	const std::string source = this->getModName(modLocalId);
	for (const std::string& setPath : sets) {
		base::JSONValue set;
		if (!this->deps_.fileSystem.readJsonFile(scripting::LuaUtils::resolveContentData(setPath, modLocalId), set))
			continue;

		std::vector<std::string> files;
		readList(set["resourceList"], files);

		for (const std::string& file : files)
			(void)this->deps_.gameGui.getResources().load(scripting::LuaUtils::resolveContentData(file, modLocalId), source);
	}
}

void scripting::LuaRuntime::tick() {
	if (this->loader_ && this->loader_->exists())
		(void)this->loader_->callMethod("tick", 0, 0);

	for (const Addon& addon : this->addons_) {
		if (addon.instance && addon.instance->hasMethod("tick"))
			(void)addon.instance->callMethod("tick", 0, 0);
	}
}

void scripting::LuaRuntime::fixedUpdate(float deltaTime) {
	this->deps_.gameGui.dispatchPendingEvents();

	if (!this->loader_ || !this->loader_->exists())
		return;

	lua_pushnumber(this->state_, deltaTime);
	(void)this->loader_->callMethod("update", 1, 0);

	for (const Addon& addon : this->addons_) {
		if (!addon.instance || !addon.instance->hasMethod("update"))
			continue;

		lua_pushnumber(this->state_, deltaTime);
		(void)addon.instance->callMethod("update", 1, 0);
	}
}

void scripting::LuaRuntime::frameUpdate(float deltaTime) {
	if (!this->loader_ || !this->loader_->exists() || !this->loader_->hasMethod("frame"))
		return;

	lua_pushnumber(this->state_, deltaTime);
	(void)this->loader_->callMethod("frame", 1, 0);
}

bool scripting::LuaRuntime::runString(const std::string& code) {
	LuaVm* vm = this->getReGuiVM();
	if (!vm) {
		LOG_ERROR(CATEGORY_LUA, "No Lua VM is running.");
		return false;
	}

	return vm->doString(code, "=console", true);
}

bool scripting::LuaRuntime::runFile(const std::filesystem::path& virtualPath) {
	LuaVm* vm = this->getReGuiVM();
	if (!vm) {
		LOG_ERROR(CATEGORY_LUA, "No Lua VM is running.");
		return false;
	}

	const std::string path = virtualPath.generic_string();

	std::string source;
	if (!this->deps_.fileSystem.readTextFile(virtualPath, source)) {
		LOG_ERROR(CATEGORY_LUA, "Failed to read the script '{}'.", path);
		return false;
	}

	LOG_INFO(CATEGORY_LUA, "Running the script '{}'.", path);
	return vm->doString(source, "@" + path, false);
}
