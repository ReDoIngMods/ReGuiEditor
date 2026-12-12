#pragma once
#include <LuaJIT/lua.h>

#include <vector>

namespace base {
	struct Uuid;
}

namespace gamegui {
	struct Container;
	struct ContainerItem;
}

namespace scripting {
	class UserdataRegistry;

	// `sm.container` and the `Container` userdata. The containers are those of gamegui::ContainerRegistry, which the JsonContainerBox of a gui shows.
	class WrapContainer final {
		static gamegui::Container& checkContainer(lua_State* L, int index);
		static void pushItem(lua_State* L, const gamegui::ContainerItem& item);
		static void pushUuidList(lua_State* L, const std::vector<base::Uuid>& uuids);
		static bool optBoolean(lua_State* L, int index, bool fallback);

		// sm.container
		static int container_beginTransaction(lua_State* L);
		static int container_endTransaction(lua_State* L);
		static int container_abortTransaction(lua_State* L);
		static int container_collect(lua_State* L);
		static int container_collectToSlot(lua_State* L);
		static int container_spend(lua_State* L);
		static int container_spendFromSlot(lua_State* L);
		static int container_swap(lua_State* L);
		static int container_moveAll(lua_State* L);
		static int container_getFirstItem(lua_State* L);
		static int container_itemUuid(lua_State* L);
		static int container_quantity(lua_State* L);
		static int container_totalQuantity(lua_State* L);
		static int container_uniqueItemUuids(lua_State* L);
		static int container_create(lua_State* L);

		// Container
		static int instance_getId(lua_State* L);
		static int instance_getSize(lua_State* L);
		static int instance_getAllowCollect(lua_State* L);
		static int instance_setAllowCollect(lua_State* L);
		static int instance_getAllowSpend(lua_State* L);
		static int instance_setAllowSpend(lua_State* L);
		static int instance_canCollect(lua_State* L);
		static int instance_canCollectAll(lua_State* L);
		static int instance_canSpend(lua_State* L);
		static int instance_clear(lua_State* L);
		static int instance_collect(lua_State* L);
		static int instance_getItem(lua_State* L);
		static int instance_getMaxStackSize(lua_State* L);
		static int instance_getRevision(lua_State* L);
		static int instance_hasChanged(lua_State* L);
		static int instance_isEmpty(lua_State* L);
		static int instance_isFull(lua_State* L);
		static int instance_resize(lua_State* L);
		static int instance_setFilters(lua_State* L);
		static int instance_setItem(lua_State* L);
		static int instance_bindOnTransaction(lua_State* L);
		static int instance_eq(lua_State* L);
	public:
		static void pushContainer(lua_State* L, const gamegui::Container& container);
		// The id of the container at the index, which must be a Container.
		[[nodiscard]] static int checkContainerId(lua_State* L, int index);
		static void wrap(lua_State* L);
	};
}
