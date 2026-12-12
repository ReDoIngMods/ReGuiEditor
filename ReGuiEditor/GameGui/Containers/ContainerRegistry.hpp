#pragma once
#include <Base/Uuid/Uuid.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace gamegui {
	struct ContainerItem {
		base::Uuid uuid;
		int instance = 0; // The instance id of a tool
		int quantity = 0;

		[[nodiscard]] bool isEmpty() const { return this->quantity <= 0; }
		[[nodiscard]] bool operator==(const ContainerItem& other) const = default;
	};

	// The items of a container: `sm.container` of the game.
	struct Container {
		static constexpr int MAX_STACK_SIZE = 65535;

		int id = 0;
		std::vector<ContainerItem> slots;
		int maxStackSize = MAX_STACK_SIZE;
		bool allowCollect = true;
		bool allowSpend = true;
		std::vector<base::Uuid> filters; // Empty allows every item
		uint32_t revision = 0;

		// Called when a transaction that changed the container ends.
		std::function<void()> onTransaction;

		[[nodiscard]] int getSize() const { return static_cast<int>(this->slots.size()); }
		[[nodiscard]] bool accepts(const base::Uuid& uuid) const;
		[[nodiscard]] bool isEmpty() const;
		[[nodiscard]] bool isFull() const;
	};

	// Every container, and the transaction that changes them. The game only changes containers inside a transaction, which ends in all changes or none;
	// a change outside one is applied right away here.
	class ContainerRegistry {
		struct Saved {
			int id;
			std::vector<ContainerItem> slots;
		};

		std::vector<std::unique_ptr<Container>> containers_;
		int nextId_ = 1;
		int hotbarId_ = 0;
		int inventoryId_ = 0;

		bool isInTransaction_ = false;
		std::vector<Saved> saved_;

		void touch(Container& container);
		void changed(Container& container);
	public:
		static constexpr int HOTBAR_SIZE = 10;
		static constexpr int INVENTORY_SIZE = 40;

		[[nodiscard]] Container& create(int size, int maxStackSize = Container::MAX_STACK_SIZE);
		[[nodiscard]] Container* find(int id);

		// The container of the hotbar a gui with a `Hotbar` shows.
		[[nodiscard]] Container& getHotbar();

		// The player's backpack, which a gui shows in its lower grid.
		[[nodiscard]] Container& getInventory();

		[[nodiscard]] bool isInTransaction() const { return this->isInTransaction_; }
		[[nodiscard]] bool beginTransaction();
		[[nodiscard]] bool endTransaction();
		void abortTransaction();

		[[nodiscard]] int getTotalQuantity(const Container& container, const base::Uuid& uuid) const;
		[[nodiscard]] std::vector<base::Uuid> getUniqueUuids(const Container& container) const;

		// Whether `quantity` of the item fits, without changing anything. A slot of -1 is any slot.
		[[nodiscard]] bool canCollect(const Container& container, const base::Uuid& uuid, int quantity, int slot = -1) const;
		[[nodiscard]] bool canSpend(const Container& container, const base::Uuid& uuid, int quantity, int slot = -1) const;

		// The number of items that went in or out. Without `mustAll` as many as possible do, with it all of them or none.
		int collect(Container& container, const base::Uuid& uuid, int quantity, bool mustAll = true, int slot = -1);
		int spend(Container& container, const base::Uuid& uuid, int quantity, bool mustAll = true, int avoidSlot = -1, int slot = -1);

		bool setItem(Container& container, int slot, const base::Uuid& uuid, int quantity, int instance = 0);
		void clear(Container& container);
		void resize(Container& container, int size, int maxStackSize);

		// Swaps two slots, of the same container or two. False if an item does not fit where it would go.
		bool swap(Container& from, Container& to, int fromSlot, int toSlot);

		// Moves everything from one container to another. With `mustAll` nothing moves unless everything does.
		void moveAll(Container& from, Container& to, bool mustAll = true);

		// What a drag of one slot onto another does: the stack joins a stack of the same item, goes to an empty slot, or swaps with the other item.
		bool moveSlot(Container& from, Container& to, int fromSlot, int toSlot);

		// The first slot of `to` that takes the item in `fromSlot` of `from`, by merging or by being empty; moves as much of it as fits.
		bool moveToAny(Container& from, int fromSlot, Container& to);
	};
}
