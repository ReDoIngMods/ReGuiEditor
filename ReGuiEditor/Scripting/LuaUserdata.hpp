#pragma once
#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace scripting {
	template <typename T>
	struct UserdataType {
		inline static const char* name = nullptr;
	};

	namespace LuaUserdata {
		template <typename T, typename... Arguments>
		T& create(lua_State* L, Arguments&&... arguments) {
			T* object = new (lua_newuserdata(L, sizeof(T))) T(std::forward<Arguments>(arguments)...);

			luaL_getmetatable(L, UserdataType<T>::name);
			lua_setmetatable(L, -2);
			return *object;
		}

		template <typename T>
		[[nodiscard]] T* test(lua_State* L, int index) {
			void* object = lua_touserdata(L, index);
			if (!object || !lua_getmetatable(L, index))
				return nullptr;

			luaL_getmetatable(L, UserdataType<T>::name);
			const bool matches = lua_rawequal(L, -1, -2) != 0;
			lua_pop(L, 2);

			return matches ? static_cast<T*>(object) : nullptr;
		}

		template <typename T>
		[[nodiscard]] T& check(lua_State* L, int index) {
			return *static_cast<T*>(luaL_checkudata(L, index, UserdataType<T>::name));
		}

		template <typename T, float T::* Member>
		int getFloatField(lua_State* L) {
			lua_pushnumber(L, check<T>(L, 1).*Member);
			return 1;
		}

		template <typename T, float T::* Member>
		int setFloatField(lua_State* L) {
			check<T>(L, 1).*Member = static_cast<float>(luaL_checknumber(L, 2));
			return 0;
		}
	}

	// Describes how one C++ type appears in Lua: its methods, property getters/setters and metamethods.
	class UserdataDefinition {
		friend class UserdataRegistry;

		struct Entry {
			std::string name;
			lua_CFunction function;
		};

		std::string name_;
		int typeId_;

		std::vector<Entry> methods_;
		std::vector<Entry> getters_;
		std::vector<Entry> setters_;
		std::vector<Entry> metamethods_;

		lua_CFunction destructor_ = nullptr;

		template <typename T>
		static int destroy(lua_State* L) {
			static_cast<T*>(lua_touserdata(L, 1))->~T();
			return 0;
		}
	public:
		UserdataDefinition(std::string name, int typeId) : name_(std::move(name)), typeId_(typeId) {}

		void addMethod(const char* name, lua_CFunction function) { this->methods_.push_back({ name, function }); }
		void addGetter(const char* name, lua_CFunction function) { this->getters_.push_back({ name, function }); }
		void addSetter(const char* name, lua_CFunction function) { this->setters_.push_back({ name, function }); }
		void addMetamethod(const char* name, lua_CFunction function) { this->metamethods_.push_back({ name, function }); }

		template <typename T, float T::* Member>
		void addFloatField(const char* name) {
			this->addGetter(name, &LuaUserdata::getFloatField<T, Member>);
			this->addSetter(name, &LuaUserdata::setFloatField<T, Member>);
		}

		template <typename T>
		void bind() {
			UserdataType<T>::name = this->name_.c_str();
			this->destructor_ = std::is_trivially_destructible_v<T> ? nullptr : &destroy<T>;
		}

		[[nodiscard]] const std::string& getName() const { return this->name_; }
	};

	class UserdataRegistry {
		std::vector<std::unique_ptr<UserdataDefinition>> definitions_;
		bool isRegistered_ = false;

		static int indexDispatch(lua_State* L);
		static int newIndexDispatch(lua_State* L);
		static void registerMetatable(lua_State* L, const UserdataDefinition& definition);
	public:
		[[nodiscard]] UserdataDefinition* createDefinition(const std::string& name, int typeId);

		// Creates the metatables of every definition; call once, after all bindings have been wrapped.
		void registerAll(lua_State* L);
	};
}
