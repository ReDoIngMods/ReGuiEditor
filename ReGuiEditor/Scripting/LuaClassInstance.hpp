#pragma once
#include "LuaUtil.hpp"

#include <Base/Uuid/Uuid.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <optional>
#include <string>

namespace scripting {
	class LuaVm;

	enum class LuaClassType {
		Loader,
		Addon
	};

	class LuaClassInstance {
		LuaVm* vm_ = nullptr;
		LuaClassType type_;
		std::string className_;
		int instanceRef_ = LUA_NOREF;

		bool pushClass();
	public:
		LuaClassInstance(LuaVm* vm, LuaClassType type, const std::string& className) : vm_(vm), type_(type), className_(className) {}

		[[nodiscard]] bool create();
		[[nodiscard]] bool refresh();
		void destroy();

		[[nodiscard]] bool exists() const { return this->instanceRef_ != LUA_NOREF; }
		// Whether the instance has a function of that name. A Loader must have all the methods the editor calls; an Addon only the ones it wants to use.
		[[nodiscard]] bool hasMethod(const std::string& methodName) const;
		[[nodiscard]] LuaVm& getVM() const { return *this->vm_; }
		[[nodiscard]] lua_State* getState() const;
		[[nodiscard]] LuaClassType getType() const { return this->type_; }

		// Expects `argCount` arguments on the Lua stack; consumes them and leaves `resultCount` results.
		// Nothing added in the Lua stack if the call fails.
		[[nodiscard]] bool callMethod(const std::string& methodName, int argCount, int resultCount);

		// The calls below push the arguments, call the method, let a reader take the result off the Lua stack and put the stack back.
		// An argument is a Uuid, a string, a number, or a callable that pushes it (see LuaUtils::pushArgument). They return false if the call failed.

		// Calls the method, which returns `resultCount` values, and passes `read(L, index)` the last one, where `index` is its place on the stack.
		template <typename Reader, typename... Arguments>
		[[nodiscard]] bool callWith(const std::string& methodName, int resultCount, Reader read, const Arguments&... arguments) {
			lua_State* L = this->getState();
			if (!lua_checkstack(L, static_cast<int>(sizeof...(Arguments)) + 4))
				return false;

			const int top = lua_gettop(L);
			(LuaUtils::pushArgument(L, arguments), ...);

			const bool success = this->callMethod(methodName, static_cast<int>(sizeof...(Arguments)), resultCount);
			if (success && resultCount > 0)
				read(L, lua_gettop(L));

			lua_settop(L, top);
			return success;
		}

		// For a method that returns one value, which `read(L, index)` takes.
		template <typename Reader, typename... Arguments>
		[[nodiscard]] bool call(const std::string& methodName, Reader read, const Arguments&... arguments) {
			return this->callWith(methodName, 1, read, arguments...);
		}

		// For a method that returns nothing.
		template <typename... Arguments>
		[[nodiscard]] bool callVoid(const std::string& methodName, const Arguments&... arguments) {
			return this->callWith(methodName, 0, [](lua_State*, int) -> void {}, arguments...);
		}

		// For a method that returns a boolean. False if the call failed or returned false.
		template <typename... Arguments>
		[[nodiscard]] bool callBoolean(const std::string& methodName, const Arguments&... arguments) {
			bool result = false;
			const bool success = this->call(methodName, [&](lua_State* L, int index) -> void {
				result = lua_isboolean(L, index) && lua_toboolean(L, index) != 0;
			}, arguments...);

			return success && result;
		}

		// For a method that returns a Uuid or nil. Empty if the call failed or returned nil.
		template <typename... Arguments>
		[[nodiscard]] std::optional<base::Uuid> callUuid(const std::string& methodName, const Arguments&... arguments) {
			std::optional<base::Uuid> result;
			const bool success = this->call(methodName, [&](lua_State* L, int index) -> void {
				result = LuaUtils::readUuid(L, index);
			}, arguments...);

			return success ? result : std::nullopt;
		}
	};
}
