#include "LuaVm.hpp"

#include "LuaClassInstance.hpp"
#include "LuaError.hpp"
#include "LuaUtil.hpp"

#include "Bindings/WrapJson.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>


#include <Base/Uuid/Uuid.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <format>
#include <memory>
#include <string>
#include <utility>



// A failed entry script keeps the VM alive in debug builds so the watcher can hot-reload a fixed one.
#if defined(_DEBUG) || defined(DEBUG)
constexpr bool KEEP_ALIVE_ON_ENTRY_FAILURE = true;
#else
constexpr bool KEEP_ALIVE_ON_ENTRY_FAILURE = false;
#endif

static std::string popString(lua_State* L, const char* fallback) {
	std::string result = fallback;
	if (lua_isstring(L, -1))
		result = lua_tostring(L, -1);

	lua_pop(L, 1);
	return result;
}

// How a value reads in the console: __tostring when it has one, otherwise by type.
static std::string describeValue(lua_State* L, int index) {
	if (luaL_callmeta(L, index, "__tostring"))
		return popString(L, "?");

	switch (lua_type(L, index)) {
	case LUA_TNIL: return "nil";
	case LUA_TBOOLEAN: return lua_toboolean(L, index) ? "true" : "false";
	case LUA_TNUMBER:
	case LUA_TSTRING: return lua_tostring(L, index);
	default: return std::format("{}: {}", luaL_typename(L, index), lua_topointer(L, index));
	}
}

scripting::LuaVm::LuaVm(lua_State* state, const base::Uuid& modLocalId, platform::FileSystem& fileSystem, base::HotReloadManager& hotReload) : base::HotReloadable(hotReload), state_(state), modLocalId_(modLocalId), envKey_("env." + modLocalId.toString()), fileSystem_(fileSystem), scriptWatcher_(fileSystem) {}

void scripting::LuaVm::reportLoadError() {
	LuaError error;
	error.message = popString(this->state_, LuaError::UNKNOWN_MESSAGE);
	this->reportError(error);
}

void scripting::LuaVm::reportError(const LuaError& error) {
	LOG_ERROR(CATEGORY_LUA, "{}", error.message);

	if (!error.frames.empty())
		LOG_WARNING(CATEGORY_LUA, "{}", error.formatTraceback());
}

int scripting::LuaVm::errorHandler(lua_State* L) {
	LuaVm* self = LuaUtils::getLuaVM(L);
	if (!self)
		return luaL_error(L, "LuaVm::errorHandler called without a valid LuaVm instance");

	self->pendingError_.reset();
	self->pendingError_.setMessage(lua_tostring(L, 1), luaL_typename(L, 1));

	lua_Debug debug;
	for (int level = 1; lua_getstack(L, level, &debug); ++level) {
		lua_getinfo(L, "nSl", &debug);

		LuaStackFrame frame;
		frame.source = debug.short_src;
		frame.function = debug.name ? debug.name : "";
		frame.what = debug.what;
		frame.line = debug.currentline;

		self->pendingError_.frames.push_back(std::move(frame));
	}

	return 1;
}

void scripting::LuaVm::createEnvironment() {
	lua_State* L = this->state_;

	lua_newtable(L);

	lua_newtable(L);
	lua_getglobal(L, "unsafe_env");
	lua_setfield(L, -2, "__index");
	lua_setmetatable(L, -2);

	lua_pushvalue(L, -1);
	lua_setfield(L, -2, "_G");

	lua_setfield(L, LUA_REGISTRYINDEX, this->envKey_.c_str());

	lua_pushcfunction(L, &LuaVm::errorHandler);
	this->errorHandlerRef_ = luaL_ref(L, LUA_REGISTRYINDEX);

	this->initialized_ = true;
}

void scripting::LuaVm::destroyEnvironment() {
	lua_State* L = this->state_;

	for (const std::unique_ptr<LuaClassInstance>& classInstance : this->classInstances_)
		classInstance->destroy();

	this->classInstances_.clear();

	luaL_unref(L, LUA_REGISTRYINDEX, this->errorHandlerRef_);
	this->errorHandlerRef_ = LUA_NOREF;

	lua_pushnil(L);
	lua_setfield(L, LUA_REGISTRYINDEX, this->envKey_.c_str());
	lua_gc(L, LUA_GCCOLLECT, 0);

	this->initialized_ = false;
	this->scriptWatcher_.clearFiles();
}

bool scripting::LuaVm::initialize() {
	if (this->isInitialized())
		return true;

	LOG_INFO(CATEGORY_LUA, "Initializing the Lua VM of mod {}.", this->modLocalId_.toString());
	this->createEnvironment();
	return true;
}

scripting::LuaClassInstance* scripting::LuaVm::loadClass(LuaClassType type, const std::string& scriptPath, const std::string& className) {
	LuaClassInstance& classInstance = *this->classInstances_.emplace_back(std::make_unique<LuaClassInstance>(this, type, className));
	if ((this->doFile(scriptPath) && classInstance.create()) || KEEP_ALIVE_ON_ENTRY_FAILURE)
		return &classInstance;

	this->classInstances_.pop_back();
	return nullptr;
}

void scripting::LuaVm::cleanup() {
	if (!this->isInitialized())
		return;

	LOG_INFO(CATEGORY_LUA, "Cleaning up the Lua VM of mod {}.", this->modLocalId_.toString());
	this->destroyEnvironment();
}

void scripting::LuaVm::reload() {
	if (!this->isInitialized())
		return;

	bool reloaded = false;
	for (const std::string& path : this->scriptWatcher_.collectChangedFiles()) {
		if (this->doFile(path))
			reloaded = true;
		else
			LOG_ERROR(CATEGORY_LUA, "Failed to reload the changed script '{}'.", path);
	}

	if (!reloaded)
		return;

	for (const std::unique_ptr<LuaClassInstance>& classInstance : this->classInstances_)
		(void)classInstance->refresh();
}

int scripting::LuaVm::loadFile(const std::string& path) {
	const std::string resolvedPath = LuaUtils::resolveContentData(path, this->modLocalId_);

	this->scriptWatcher_.watchFile(resolvedPath);

	std::string content;
	if (!this->fileSystem_.readTextFile(resolvedPath, content)) {
		lua_pushfstring(this->state_, "cannot read file '%s'", path.c_str());
		return LUA_ERRFILE;
	}

	const std::string chunkName = "@" + resolvedPath;
	const int status = luaL_loadbufferx(this->state_, content.data(), content.size(), chunkName.c_str(), "t");
	if (status != LUA_OK)
		return status;

	lua_getfield(this->state_, LUA_REGISTRYINDEX, this->envKey_.c_str());
	lua_setfenv(this->state_, -2);
	return LUA_OK;
}

bool scripting::LuaVm::doFile(const std::string& path) {
	if (!this->isInitialized()) {
		LOG_ERROR(CATEGORY_LUA, "The Lua state is not initialized; cannot run {}.", path);
		return false;
	}

	if (this->loadFile(path) != LUA_OK) {
		this->reportLoadError();
		return false;
	}

	return this->protectedCall(0, 0);
}

bool scripting::LuaVm::doString(const std::string& code, const std::string& chunkName, bool logResults) {
	if (!logResults)
		return this->execute(code, chunkName, false, {});

	return this->execute(code, chunkName, true, [](lua_State* L, int first, int last) -> void {
		std::string line;
		for (int index = first; index <= last; ++index) {
			if (index > first)
				line += '\t';

			line += describeValue(L, index);
		}

		if (!line.empty())
			LOG_INFO(CATEGORY_LUA, "{}", line);
	});
}

bool scripting::LuaVm::evaluate(const std::string& code, const std::string& chunkName, std::vector<base::JSONValue>& results) {
	return this->execute(code, chunkName, true, [&results](lua_State* L, int first, int last) -> void {
		for (int index = first; index <= last; ++index) {
			const int type = lua_type(L, index);

			base::JSONValue value;
			std::string error;
			if ((type == LUA_TBOOLEAN || type == LUA_TNUMBER || type == LUA_TSTRING || type == LUA_TTABLE) && WrapJson::toJson(L, index, value, error))
				results.push_back(std::move(value));
			else
				results.push_back(base::JSONValue(describeValue(L, index)));
		}
	});
}

bool scripting::LuaVm::execute(const std::string& code, const std::string& chunkName, bool expressionFirst, const std::function<void(lua_State*, int, int)>& onResults) {
	if (!this->isInitialized()) {
		LOG_ERROR(CATEGORY_LUA, "The Lua state is not initialized; cannot run code.");
		return false;
	}

	lua_State* L = this->state_;

	// A console line is tried as an expression first so that `1 + 1` prints 2.
	int status = LUA_ERRSYNTAX;
	if (expressionFirst) {
		const std::string expression = "return " + code;
		status = luaL_loadbufferx(L, expression.data(), expression.size(), chunkName.c_str(), "t");
		if (status != LUA_OK)
			lua_pop(L, 1);
	}

	if (status != LUA_OK)
		status = luaL_loadbufferx(L, code.data(), code.size(), chunkName.c_str(), "t");

	if (status != LUA_OK) {
		this->reportLoadError();
		return false;
	}

	lua_getfield(L, LUA_REGISTRYINDEX, this->envKey_.c_str());
	lua_setfenv(L, -2);

	// The chunk sits at `first`; once the protected call returns, its results start there.
	const int first = lua_gettop(L);
	if (!this->protectedCall(0, expressionFirst ? LUA_MULTRET : 0))
		return false;

	if (expressionFirst) {
		if (onResults)
			onResults(L, first, lua_gettop(L));

		lua_settop(L, first - 1);
	}

	return true;
}

bool scripting::LuaVm::getField(const std::string& fieldName) {
	lua_State* L = this->state_;
	if (!this->isInitialized()) {
		LOG_ERROR(CATEGORY_LUA, "The Lua state is not initialized; cannot get field {}.", fieldName);
		lua_pushnil(L);
		return false;
	}

	lua_getfield(L, LUA_REGISTRYINDEX, this->envKey_.c_str());
	lua_getfield(L, -1, fieldName.c_str());
	lua_remove(L, -2);

	return !lua_isnil(L, -1);
}

bool scripting::LuaVm::protectedCall(int argCount, int resultCount) {
	lua_State* L = this->state_;
	if (!this->isInitialized()) {
		lua_pop(L, argCount + 1);
		LOG_ERROR(CATEGORY_LUA, "The Lua state is not initialized; cannot make a protected call.");
		return false;
	}

	const int handlerIndex = lua_gettop(L) - argCount;
	lua_rawgeti(L, LUA_REGISTRYINDEX, this->errorHandlerRef_);
	lua_insert(L, handlerIndex);

	this->pendingError_.reset();

	LuaVm* previousVM = LuaUtils::getLuaVM(L);
	LuaUtils::setLuaVM(L, this);

	const int status = lua_pcall(L, argCount, resultCount, handlerIndex);

	LuaUtils::setLuaVM(L, previousVM);

	lua_remove(L, handlerIndex);
	if (status == LUA_OK)
		return true;

	const std::string rawMessage = popString(L, LuaError::UNKNOWN_MESSAGE);
	if (this->pendingError_.frames.empty())
		this->pendingError_.message = rawMessage;

	this->reportError(this->pendingError_);
	return false;
}

bool scripting::LuaVm::callFunction(const std::string& functionName, int argCount, int resultCount) {
	lua_State* L = this->state_;

	if (!this->isInitialized()) {
		lua_pop(L, argCount);

		LOG_ERROR(CATEGORY_LUA, "The Lua state is not initialized; cannot call {}.", functionName);
		return false;
	}

	if (!this->getField(functionName)) {
		lua_pop(L, argCount + 1);

		LOG_ERROR(CATEGORY_LUA, "Function {} does not exist in the LuaVm.", functionName);
		return false;
	}

	if (!lua_isfunction(L, -1)) {
		lua_pop(L, argCount + 1);

		LOG_ERROR(CATEGORY_LUA, "Field {} is not a function in the LuaVm.", functionName);
		return false;
	}

	lua_insert(L, -(argCount + 1));
	return this->protectedCall(argCount, resultCount);
}
