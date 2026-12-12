#include "WrapContainer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <GameGui/Containers/ContainerRegistry.hpp>
#include <GameGui/GameGui.hpp>
#include <Scripting/LuaRuntime.hpp>
#include <Scripting/LuaUserdata.hpp>
#include <Scripting/LuaUtil.hpp>
#include <Scripting/LuaVm.hpp>

#include <LuaJIT/lauxlib.h>
#include <LuaJIT/lua.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct ContainerHandle {
	int id = 0;
};

[[nodiscard]] static gamegui::ContainerRegistry& getRegistry(lua_State* L) {
	return scripting::getEnvironment(L).gameGui.getContainers();
}

gamegui::Container& scripting::WrapContainer::checkContainer(lua_State* L, int index) {
	const ContainerHandle& handle = LuaUserdata::check<ContainerHandle>(L, index);

	gamegui::Container* container = getRegistry(L).find(handle.id);
	if (!container)
		luaL_error(L, "Container does not exist");

	return *container;
}

void scripting::WrapContainer::pushContainer(lua_State* L, const gamegui::Container& container) {
	LuaUserdata::create<ContainerHandle>(L, ContainerHandle{ container.id });
}

int scripting::WrapContainer::checkContainerId(lua_State* L, int index) {
	return checkContainer(L, index).id;
}

void scripting::WrapContainer::pushItem(lua_State* L, const gamegui::ContainerItem& item) {
	lua_createtable(L, 0, 3);

	LuaUtils::pushArgument(L, item.isEmpty() ? base::Uuid() : item.uuid);
	lua_setfield(L, -2, "uuid");

	lua_pushinteger(L, item.instance);
	lua_setfield(L, -2, "instance");

	lua_pushinteger(L, item.isEmpty() ? 0 : item.quantity);
	lua_setfield(L, -2, "quantity");
}

void scripting::WrapContainer::pushUuidList(lua_State* L, const std::vector<base::Uuid>& uuids) {
	lua_createtable(L, static_cast<int>(uuids.size()), 0);
	for (size_t index = 0; index < uuids.size(); ++index) {
		LuaUtils::pushArgument(L, uuids[index]);
		lua_rawseti(L, -2, static_cast<int>(index + 1));
	}
}

bool scripting::WrapContainer::optBoolean(lua_State* L, int index, bool fallback) {
	if (lua_isnoneornil(L, index))
		return fallback;

	luaL_checktype(L, index, LUA_TBOOLEAN);
	return lua_toboolean(L, index) != 0;
}

[[nodiscard]] static base::Uuid checkUuid(lua_State* L, int index) {
	const std::optional<base::Uuid> uuid = scripting::LuaUtils::readUuid(L, index);
	if (!uuid)
		luaL_argerror(L, index, lua_pushfstring(L, "Uuid expected, got %s", luaL_typename(L, index)));

	return *uuid;
}

// The slots are numbered from 0 in Lua.
[[nodiscard]] static int checkSlot(lua_State* L, int index) {
	return static_cast<int>(luaL_checkinteger(L, index));
}

int scripting::WrapContainer::container_beginTransaction(lua_State* L) {
	lua_pushboolean(L, getRegistry(L).beginTransaction());
	return 1;
}

int scripting::WrapContainer::container_endTransaction(lua_State* L) {
	lua_pushboolean(L, getRegistry(L).endTransaction());
	return 1;
}

int scripting::WrapContainer::container_abortTransaction(lua_State* L) {
	getRegistry(L).abortTransaction();
	return 0;
}

int scripting::WrapContainer::container_collect(lua_State* L) {
	gamegui::Container& container = checkContainer(L, 1);
	const base::Uuid uuid = checkUuid(L, 2);
	const int quantity = static_cast<int>(luaL_checkinteger(L, 3));

	lua_pushinteger(L, getRegistry(L).collect(container, uuid, quantity, optBoolean(L, 4, true)));
	return 1;
}

int scripting::WrapContainer::container_collectToSlot(lua_State* L) {
	gamegui::Container& container = checkContainer(L, 1);
	const int slot = checkSlot(L, 2);
	const base::Uuid uuid = checkUuid(L, 3);
	const int quantity = static_cast<int>(luaL_checkinteger(L, 4));

	lua_pushinteger(L, slot < 0 || slot >= container.getSize() ? 0 : getRegistry(L).collect(container, uuid, quantity, optBoolean(L, 5, true), slot));
	return 1;
}

int scripting::WrapContainer::container_spend(lua_State* L) {
	gamegui::Container& container = checkContainer(L, 1);
	const base::Uuid uuid = checkUuid(L, 2);
	const int quantity = static_cast<int>(luaL_checkinteger(L, 3));
	const int avoidSlot = lua_isnoneornil(L, 5) ? -1 : static_cast<int>(luaL_checkinteger(L, 5));

	lua_pushinteger(L, getRegistry(L).spend(container, uuid, quantity, optBoolean(L, 4, true), avoidSlot));
	return 1;
}

int scripting::WrapContainer::container_spendFromSlot(lua_State* L) {
	gamegui::Container& container = checkContainer(L, 1);
	const int slot = checkSlot(L, 2);
	const base::Uuid uuid = checkUuid(L, 3);
	const int quantity = static_cast<int>(luaL_checkinteger(L, 4));

	lua_pushinteger(L, slot < 0 || slot >= container.getSize() ? 0 : getRegistry(L).spend(container, uuid, quantity, optBoolean(L, 5, true), -1, slot));
	return 1;
}

int scripting::WrapContainer::container_swap(lua_State* L) {
	gamegui::Container& first = checkContainer(L, 1);
	gamegui::Container& second = checkContainer(L, 2);

	lua_pushboolean(L, getRegistry(L).swap(first, second, checkSlot(L, 3), checkSlot(L, 4)));
	return 1;
}

int scripting::WrapContainer::container_moveAll(lua_State* L) {
	gamegui::Container& from = checkContainer(L, 1);
	gamegui::Container& to = checkContainer(L, 2);

	getRegistry(L).moveAll(from, to, optBoolean(L, 3, true));
	return 0;
}

int scripting::WrapContainer::container_getFirstItem(lua_State* L) {
	const gamegui::Container& container = checkContainer(L, 1);

	const auto first = std::find_if(container.slots.begin(), container.slots.end(), [](const gamegui::ContainerItem& item) -> bool { return !item.isEmpty(); });
	pushItem(L, first == container.slots.end() ? gamegui::ContainerItem() : *first);
	return 1;
}

int scripting::WrapContainer::container_itemUuid(lua_State* L) {
	const gamegui::Container& container = checkContainer(L, 1);

	std::vector<base::Uuid> uuids;
	for (const gamegui::ContainerItem& item : container.slots) {
		if (!item.isEmpty())
			uuids.push_back(item.uuid);
	}

	pushUuidList(L, uuids);
	return 1;
}

int scripting::WrapContainer::container_quantity(lua_State* L) {
	const gamegui::Container& container = checkContainer(L, 1);

	lua_newtable(L);
	int index = 1;
	for (const gamegui::ContainerItem& item : container.slots) {
		if (item.isEmpty())
			continue;

		lua_pushinteger(L, item.quantity);
		lua_rawseti(L, -2, index++);
	}

	return 1;
}

int scripting::WrapContainer::container_totalQuantity(lua_State* L) {
	const gamegui::Container& container = checkContainer(L, 1);

	lua_pushinteger(L, getRegistry(L).getTotalQuantity(container, checkUuid(L, 2)));
	return 1;
}

int scripting::WrapContainer::container_uniqueItemUuids(lua_State* L) {
	const gamegui::Container& container = checkContainer(L, 1);

	pushUuidList(L, getRegistry(L).getUniqueUuids(container));
	return 1;
}

// Editor extension, not part of the game's API: there are no interactables to hold a container, so a script makes one itself.
int scripting::WrapContainer::container_create(lua_State* L) {
	const int size = static_cast<int>(luaL_checkinteger(L, 1));
	const int stackSize = lua_isnoneornil(L, 2) ? gamegui::Container::MAX_STACK_SIZE : static_cast<int>(luaL_checkinteger(L, 2));

	pushContainer(L, getRegistry(L).create(size, stackSize));
	return 1;
}

int scripting::WrapContainer::instance_getId(lua_State* L) {
	lua_pushinteger(L, checkContainer(L, 1).id);
	return 1;
}

int scripting::WrapContainer::instance_getSize(lua_State* L) {
	lua_pushinteger(L, checkContainer(L, 1).getSize());
	return 1;
}

int scripting::WrapContainer::instance_getAllowCollect(lua_State* L) {
	lua_pushboolean(L, checkContainer(L, 1).allowCollect);
	return 1;
}

int scripting::WrapContainer::instance_setAllowCollect(lua_State* L) {
	checkContainer(L, 1).allowCollect = lua_toboolean(L, 2) != 0;
	return 0;
}

int scripting::WrapContainer::instance_getAllowSpend(lua_State* L) {
	lua_pushboolean(L, checkContainer(L, 1).allowSpend);
	return 1;
}

int scripting::WrapContainer::instance_setAllowSpend(lua_State* L) {
	checkContainer(L, 1).allowSpend = lua_toboolean(L, 2) != 0;
	return 0;
}

int scripting::WrapContainer::instance_canCollect(lua_State* L) {
	const gamegui::Container& container = checkContainer(L, 1);

	lua_pushboolean(L, getRegistry(L).canCollect(container, checkUuid(L, 2), static_cast<int>(luaL_checkinteger(L, 3))));
	return 1;
}

int scripting::WrapContainer::instance_canCollectAll(lua_State* L) {
	const gamegui::Container& container = checkContainer(L, 1);
	luaL_checktype(L, 2, LUA_TTABLE);
	luaL_checktype(L, 3, LUA_TTABLE);

	// The items together have to fit, so they are put into a copy.
	gamegui::ContainerRegistry probe;
	gamegui::Container& copy = probe.create(container.getSize(), container.maxStackSize);
	copy.slots = container.slots;
	copy.filters = container.filters;
	copy.allowCollect = container.allowCollect;

	const int count = static_cast<int>(lua_objlen(L, 2));
	bool fits = true;
	for (int index = 1; index <= count && fits; ++index) {
		lua_rawgeti(L, 2, index);
		lua_rawgeti(L, 3, index);

		const std::optional<base::Uuid> uuid = LuaUtils::readUuid(L, -2);
		const int quantity = lua_isnumber(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : 0;
		fits = uuid && probe.collect(copy, *uuid, quantity, true) == quantity;

		lua_pop(L, 2);
	}

	lua_pushboolean(L, fits);
	return 1;
}

int scripting::WrapContainer::instance_canSpend(lua_State* L) {
	const gamegui::Container& container = checkContainer(L, 1);

	lua_pushboolean(L, getRegistry(L).canSpend(container, checkUuid(L, 2), static_cast<int>(luaL_checkinteger(L, 3))));
	return 1;
}

int scripting::WrapContainer::instance_clear(lua_State* L) {
	getRegistry(L).clear(checkContainer(L, 1));
	return 0;
}

int scripting::WrapContainer::instance_collect(lua_State* L) {
	return container_collect(L);
}

int scripting::WrapContainer::instance_getItem(lua_State* L) {
	const gamegui::Container& container = checkContainer(L, 1);
	const int slot = checkSlot(L, 2);

	pushItem(L, slot >= 0 && slot < container.getSize() ? container.slots[static_cast<size_t>(slot)] : gamegui::ContainerItem());
	return 1;
}

int scripting::WrapContainer::instance_getMaxStackSize(lua_State* L) {
	lua_pushinteger(L, checkContainer(L, 1).maxStackSize);
	return 1;
}

int scripting::WrapContainer::instance_getRevision(lua_State* L) {
	lua_pushinteger(L, checkContainer(L, 1).revision);
	return 1;
}

// The game compares ticks; the revision is what a change counts here, so the argument is read as one.
int scripting::WrapContainer::instance_hasChanged(lua_State* L) {
	lua_pushboolean(L, static_cast<lua_Integer>(checkContainer(L, 1).revision) > luaL_checkinteger(L, 2));
	return 1;
}

int scripting::WrapContainer::instance_isEmpty(lua_State* L) {
	lua_pushboolean(L, checkContainer(L, 1).isEmpty());
	return 1;
}

int scripting::WrapContainer::instance_isFull(lua_State* L) {
	lua_pushboolean(L, checkContainer(L, 1).isFull());
	return 1;
}

int scripting::WrapContainer::instance_resize(lua_State* L) {
	gamegui::Container& container = checkContainer(L, 1);
	const int size = static_cast<int>(luaL_checkinteger(L, 2));
	const int stackSize = lua_isnoneornil(L, 3) ? gamegui::Container::MAX_STACK_SIZE : static_cast<int>(luaL_checkinteger(L, 3));

	getRegistry(L).resize(container, size, stackSize);
	return 0;
}

int scripting::WrapContainer::instance_setFilters(lua_State* L) {
	gamegui::Container& container = checkContainer(L, 1);
	luaL_checktype(L, 2, LUA_TTABLE);

	container.filters.clear();
	const int count = static_cast<int>(lua_objlen(L, 2));
	for (int index = 1; index <= count; ++index) {
		lua_rawgeti(L, 2, index);
		if (const std::optional<base::Uuid> uuid = LuaUtils::readUuid(L, -1))
			container.filters.push_back(*uuid);

		lua_pop(L, 1);
	}

	return 0;
}

int scripting::WrapContainer::instance_setItem(lua_State* L) {
	gamegui::Container& container = checkContainer(L, 1);
	const int slot = checkSlot(L, 2);
	const base::Uuid uuid = checkUuid(L, 3);
	const int quantity = static_cast<int>(luaL_checkinteger(L, 4));
	const int instance = lua_isnoneornil(L, 5) ? 0 : static_cast<int>(luaL_checkinteger(L, 5));

	lua_pushboolean(L, getRegistry(L).setItem(container, slot, uuid, quantity, instance));
	return 1;
}

// The callback is a function name, called on the object if there is one and as a global otherwise, once a transaction that changed the container ended.
int scripting::WrapContainer::instance_bindOnTransaction(lua_State* L) {
	gamegui::Container& container = checkContainer(L, 1);
	const std::string callback = luaL_checkstring(L, 2);

	int objectRef = LUA_NOREF;
	if (!lua_isnoneornil(L, 3)) {
		luaL_checktype(L, 3, LUA_TTABLE);
		lua_pushvalue(L, 3);
		objectRef = luaL_ref(L, LUA_REGISTRYINDEX);
	}

	const ScriptEnvironment& environment = getEnvironment(L);
	LuaRuntime* runtime = &environment.runtime;

	const LuaVm* creator = LuaUtils::getLuaVM(L);
	if (!creator)
		creator = runtime->getReGuiVM();

	if (!creator)
		return 0;

	container.onTransaction = [runtime, modLocalId = creator->getModLocalId(), callback, objectRef]() -> void {
		LuaVm* vm = runtime->getVM(modLocalId);
		if (!vm || !vm->isInitialized())
			return;

		lua_State* state = vm->getState();
		if (objectRef == LUA_NOREF) {
			(void)vm->callFunction(callback, 0, 0);
			return;
		}

		lua_rawgeti(state, LUA_REGISTRYINDEX, objectRef);
		lua_getfield(state, -1, callback.c_str());
		if (!lua_isfunction(state, -1)) {
			lua_pop(state, 2);
			return;
		}

		lua_pushvalue(state, -2);
		if (lua_pcall(state, 1, 0, 0) != 0) {
			LOG_ERROR(CATEGORY_LUA, "Container onTransaction callback '{}' failed: {}", callback, lua_tostring(state, -1));
			lua_pop(state, 1);
		}

		lua_pop(state, 1);
	};

	return 0;
}

int scripting::WrapContainer::instance_eq(lua_State* L) {
	const ContainerHandle* first = LuaUserdata::test<ContainerHandle>(L, 1);
	const ContainerHandle* second = LuaUserdata::test<ContainerHandle>(L, 2);

	lua_pushboolean(L, first && second && first->id == second->id);
	return 1;
}

void scripting::WrapContainer::wrap(lua_State* L) {
	static const luaL_Reg functions[] = {
		{ "beginTransaction", container_beginTransaction },
		{ "endTransaction", container_endTransaction },
		{ "abortTransaction", container_abortTransaction },
		{ "collect", container_collect },
		{ "collectToSlot", container_collectToSlot },
		{ "spend", container_spend },
		{ "spendFromSlot", container_spendFromSlot },
		{ "swap", container_swap },
		{ "moveAll", container_moveAll },
		{ "getFirstItem", container_getFirstItem },
		{ "itemUuid", container_itemUuid },
		{ "quantity", container_quantity },
		{ "totalQuantity", container_totalQuantity },
		{ "uniqueItemUuids", container_uniqueItemUuids },

		{ "create", container_create },

		{ nullptr, nullptr }
	};

	UserdataRegistry& userdata = getEnvironment(L).runtime.getUserdataRegistry();

	UserdataDefinition* definition = userdata.createDefinition("Container", 1020);
	definition->bind<ContainerHandle>();

	definition->addGetter("id", instance_getId);
	definition->addGetter("size", instance_getSize);
	definition->addGetter("allowCollect", instance_getAllowCollect);
	definition->addSetter("allowCollect", instance_setAllowCollect);
	definition->addGetter("allowSpend", instance_getAllowSpend);
	definition->addSetter("allowSpend", instance_setAllowSpend);

	definition->addMethod("bindOnTransaction", instance_bindOnTransaction);
	definition->addMethod("canCollect", instance_canCollect);
	definition->addMethod("canCollectAll", instance_canCollectAll);
	definition->addMethod("canSpend", instance_canSpend);
	definition->addMethod("clear", instance_clear);
	definition->addMethod("collect", instance_collect);
	definition->addMethod("getAllowCollect", instance_getAllowCollect);
	definition->addMethod("getAllowSpend", instance_getAllowSpend);
	definition->addMethod("getItem", instance_getItem);
	definition->addMethod("getMaxStackSize", instance_getMaxStackSize);
	definition->addMethod("getRevision", instance_getRevision);
	definition->addMethod("getSize", instance_getSize);
	definition->addMethod("hasChanged", instance_hasChanged);
	definition->addMethod("isEmpty", instance_isEmpty);
	definition->addMethod("isFull", instance_isFull);
	definition->addMethod("resize", instance_resize);
	definition->addMethod("setAllowCollect", instance_setAllowCollect);
	definition->addMethod("setAllowSpend", instance_setAllowSpend);
	definition->addMethod("setFilters", instance_setFilters);
	definition->addMethod("setItem", instance_setItem);

	definition->addMetamethod("__eq", instance_eq);

	lua_newtable(L);
	luaL_register(L, nullptr, functions);
	lua_setfield(L, -2, "container");
}
