#include "LuaClassInstance.hpp"

#include "LuaVm.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <string>


lua_State* scripting::LuaClassInstance::getState() const {
	return this->vm_->getState();
}

bool scripting::LuaClassInstance::pushClass() {
	lua_State* L = this->vm_->getState();

	if (this->vm_->getField(this->className_) && lua_istable(L, -1))
		return true;

	lua_pop(L, 1);
	LOG_ERROR(CATEGORY_LUA, "Class {} is not defined in the LuaVm.", this->className_);
	return false;
}

bool scripting::LuaClassInstance::create() {
	lua_State* L = this->vm_->getState();

	if (!this->pushClass())
		return false;

	if (!this->vm_->protectedCall(0, 1))
		return false;

	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		LOG_ERROR(CATEGORY_LUA, "Constructing class {} did not return a table.", this->className_);
		return false;
	}

	this->instanceRef_ = luaL_ref(L, LUA_REGISTRYINDEX);

	if (this->type_ == LuaClassType::Addon && !this->hasMethod("init"))
		return true;

	return this->callMethod("init", 0, 0);
}

bool scripting::LuaClassInstance::hasMethod(const std::string& methodName) const {
	if (!this->exists())
		return false;

	lua_State* L = this->vm_->getState();

	lua_rawgeti(L, LUA_REGISTRYINDEX, this->instanceRef_);
	lua_getfield(L, -1, methodName.c_str());

	const bool isFunction = lua_isfunction(L, -1) != 0;
	lua_pop(L, 2);
	return isFunction;
}

bool scripting::LuaClassInstance::refresh() {
	lua_State* L = this->vm_->getState();

	if (!this->exists())
		return this->create();

	if (!this->pushClass())
		return false;

	lua_rawgeti(L, LUA_REGISTRYINDEX, this->instanceRef_);
	lua_pushvalue(L, -2);
	lua_setmetatable(L, -2);
	lua_pop(L, 2);

	if (this->type_ == LuaClassType::Addon && !this->hasMethod("refresh"))
		return true;

	return this->callMethod("refresh", 0, 0);
}

void scripting::LuaClassInstance::destroy() {
	if (!this->exists())
		return;

	luaL_unref(this->vm_->getState(), LUA_REGISTRYINDEX, this->instanceRef_);
	this->instanceRef_ = LUA_NOREF;
}

bool scripting::LuaClassInstance::callMethod(const std::string& methodName, int argCount, int resultCount) {
	lua_State* L = this->vm_->getState();

	if (!this->vm_->isInitialized() || !this->exists()) {
		lua_pop(L, argCount);
		LOG_ERROR(CATEGORY_LUA, "No {} instance to call method {} on.", this->className_, methodName);
		return false;
	}

	lua_rawgeti(L, LUA_REGISTRYINDEX, this->instanceRef_);
	lua_getfield(L, -1, methodName.c_str());

	if (!lua_isfunction(L, -1)) {
		lua_pop(L, argCount + 2);
		LOG_ERROR(CATEGORY_LUA, "Method {} does not exist on {}.", methodName, this->className_);
		return false;
	}

	lua_insert(L, -(argCount + 2));
	lua_insert(L, -(argCount + 1));

	return this->vm_->protectedCall(argCount + 1, resultCount);
}
