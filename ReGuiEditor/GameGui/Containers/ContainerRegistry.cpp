#include "ContainerRegistry.hpp"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>


bool gamegui::Container::accepts(const base::Uuid& uuid) const {
	return this->filters.empty() || std::find(this->filters.begin(), this->filters.end(), uuid) != this->filters.end();
}

bool gamegui::Container::isEmpty() const {
	return std::all_of(this->slots.begin(), this->slots.end(), [](const ContainerItem& item) -> bool { return item.isEmpty(); });
}

bool gamegui::Container::isFull() const {
	return std::all_of(this->slots.begin(), this->slots.end(), [this](const ContainerItem& item) -> bool { return item.quantity >= this->maxStackSize; });
}

gamegui::Container& gamegui::ContainerRegistry::create(int size, int maxStackSize) {
	std::unique_ptr<Container> container = std::make_unique<Container>();
	container->id = this->nextId_++;
	container->slots.assign(static_cast<size_t>(std::max(size, 0)), ContainerItem());
	container->maxStackSize = std::clamp(maxStackSize, 1, Container::MAX_STACK_SIZE);

	this->containers_.push_back(std::move(container));
	return *this->containers_.back();
}

gamegui::Container* gamegui::ContainerRegistry::find(int id) {
	for (const std::unique_ptr<Container>& container : this->containers_) {
		if (container->id == id)
			return container.get();
	}

	return nullptr;
}

gamegui::Container& gamegui::ContainerRegistry::getHotbar() {
	if (Container* hotbar = this->find(this->hotbarId_))
		return *hotbar;

	Container& hotbar = this->create(HOTBAR_SIZE);
	this->hotbarId_ = hotbar.id;
	return hotbar;
}

gamegui::Container& gamegui::ContainerRegistry::getInventory() {
	if (Container* inventory = this->find(this->inventoryId_))
		return *inventory;

	Container& inventory = this->create(INVENTORY_SIZE);
	this->inventoryId_ = inventory.id;
	return inventory;
}

void gamegui::ContainerRegistry::touch(Container& container) {
	if (!this->isInTransaction_)
		return;

	for (const Saved& saved : this->saved_) {
		if (saved.id == container.id)
			return;
	}

	this->saved_.push_back({ container.id, container.slots });
}

void gamegui::ContainerRegistry::changed(Container& container) {
	++container.revision;

	if (!this->isInTransaction_ && container.onTransaction)
		container.onTransaction();
}

bool gamegui::ContainerRegistry::beginTransaction() {
	if (this->isInTransaction_)
		return false;

	this->isInTransaction_ = true;
	this->saved_.clear();
	return true;
}

bool gamegui::ContainerRegistry::endTransaction() {
	if (!this->isInTransaction_)
		return false;

	this->isInTransaction_ = false;

	const std::vector<Saved> changed = std::move(this->saved_);
	this->saved_.clear();

	for (const Saved& saved : changed) {
		if (Container* container = this->find(saved.id); container && container->onTransaction)
			container->onTransaction();
	}

	return true;
}

void gamegui::ContainerRegistry::abortTransaction() {
	if (!this->isInTransaction_)
		return;

	this->isInTransaction_ = false;

	for (const Saved& saved : this->saved_) {
		if (Container* container = this->find(saved.id)) {
			container->slots = saved.slots;
			++container->revision;
		}
	}

	this->saved_.clear();
}

int gamegui::ContainerRegistry::getTotalQuantity(const Container& container, const base::Uuid& uuid) const {
	int total = 0;
	for (const ContainerItem& item : container.slots) {
		if (!item.isEmpty() && item.uuid == uuid)
			total += item.quantity;
	}

	return total;
}

std::vector<base::Uuid> gamegui::ContainerRegistry::getUniqueUuids(const Container& container) const {
	std::vector<base::Uuid> uuids;
	for (const ContainerItem& item : container.slots) {
		if (!item.isEmpty() && std::find(uuids.begin(), uuids.end(), item.uuid) == uuids.end())
			uuids.push_back(item.uuid);
	}

	return uuids;
}

bool gamegui::ContainerRegistry::canCollect(const Container& container, const base::Uuid& uuid, int quantity, int slot) const {
	if (quantity <= 0 || !container.allowCollect || !container.accepts(uuid))
		return false;

	int room = 0;
	for (int index = 0; index < container.getSize(); ++index) {
		if (slot >= 0 && index != slot)
			continue;

		const ContainerItem& item = container.slots[static_cast<size_t>(index)];
		if (item.isEmpty())
			room += container.maxStackSize;
		else if (item.uuid == uuid)
			room += std::max(container.maxStackSize - item.quantity, 0);
	}

	return room >= quantity;
}

bool gamegui::ContainerRegistry::canSpend(const Container& container, const base::Uuid& uuid, int quantity, int slot) const {
	if (quantity <= 0 || !container.allowSpend)
		return false;

	int available = 0;
	for (int index = 0; index < container.getSize(); ++index) {
		if (slot >= 0 && index != slot)
			continue;

		const ContainerItem& item = container.slots[static_cast<size_t>(index)];
		if (!item.isEmpty() && item.uuid == uuid)
			available += item.quantity;
	}

	return available >= quantity;
}

int gamegui::ContainerRegistry::collect(Container& container, const base::Uuid& uuid, int quantity, bool mustAll, int slot) {
	if (quantity <= 0 || !container.allowCollect || !container.accepts(uuid))
		return 0;

	if (mustAll && !this->canCollect(container, uuid, quantity, slot))
		return 0;

	this->touch(container);

	int remaining = quantity;
	const auto fill = [&](ContainerItem& item, bool isEmptySlot) -> void {
		if (remaining <= 0)
			return;

		const int room = isEmptySlot ? container.maxStackSize : container.maxStackSize - item.quantity;
		const int added = std::min(std::max(room, 0), remaining);
		if (added <= 0)
			return;

		if (isEmptySlot) {
			item.uuid = uuid;
			item.instance = 0;
			item.quantity = 0;
		}

		item.quantity += added;
		remaining -= added;
	};

	// The stacks of the item first, then the empty slots.
	for (int index = 0; index < container.getSize(); ++index) {
		ContainerItem& item = container.slots[static_cast<size_t>(index)];
		if ((slot < 0 || index == slot) && !item.isEmpty() && item.uuid == uuid)
			fill(item, false);
	}

	for (int index = 0; index < container.getSize(); ++index) {
		ContainerItem& item = container.slots[static_cast<size_t>(index)];
		if ((slot < 0 || index == slot) && item.isEmpty())
			fill(item, true);
	}

	const int collected = quantity - remaining;
	if (collected > 0)
		this->changed(container);

	return collected;
}

int gamegui::ContainerRegistry::spend(Container& container, const base::Uuid& uuid, int quantity, bool mustAll, int avoidSlot, int slot) {
	if (quantity <= 0 || !container.allowSpend)
		return 0;

	if (mustAll && !this->canSpend(container, uuid, quantity, slot))
		return 0;

	this->touch(container);

	int remaining = quantity;
	const auto take = [&](int index) -> void {
		ContainerItem& item = container.slots[static_cast<size_t>(index)];
		if (remaining <= 0 || item.isEmpty() || item.uuid != uuid || (slot >= 0 && index != slot))
			return;

		const int removed = std::min(item.quantity, remaining);
		item.quantity -= removed;
		remaining -= removed;
		if (item.quantity <= 0)
			item = ContainerItem();
	};

	// The slot to avoid is spent from last.
	for (int index = 0; index < container.getSize(); ++index) {
		if (index != avoidSlot)
			take(index);
	}

	if (avoidSlot >= 0 && avoidSlot < container.getSize())
		take(avoidSlot);

	const int spent = quantity - remaining;
	if (spent > 0)
		this->changed(container);

	return spent;
}

bool gamegui::ContainerRegistry::setItem(Container& container, int slot, const base::Uuid& uuid, int quantity, int instance) {
	if (slot < 0 || slot >= container.getSize() || quantity < 0 || quantity > container.maxStackSize)
		return false;

	if (quantity > 0 && !container.accepts(uuid))
		return false;

	this->touch(container);

	ContainerItem& item = container.slots[static_cast<size_t>(slot)];
	item = quantity > 0 ? ContainerItem{ uuid, instance, quantity } : ContainerItem();

	this->changed(container);
	return true;
}

void gamegui::ContainerRegistry::clear(Container& container) {
	this->touch(container);

	for (ContainerItem& item : container.slots)
		item = ContainerItem();

	this->changed(container);
}

void gamegui::ContainerRegistry::resize(Container& container, int size, int maxStackSize) {
	this->touch(container);

	container.slots.resize(static_cast<size_t>(std::max(size, 0)));
	container.maxStackSize = std::clamp(maxStackSize, 1, Container::MAX_STACK_SIZE);

	this->changed(container);
}

bool gamegui::ContainerRegistry::swap(Container& from, Container& to, int fromSlot, int toSlot) {
	if (fromSlot < 0 || fromSlot >= from.getSize() || toSlot < 0 || toSlot >= to.getSize())
		return false;

	ContainerItem& first = from.slots[static_cast<size_t>(fromSlot)];
	ContainerItem& second = to.slots[static_cast<size_t>(toSlot)];

	if (!first.isEmpty() && (!to.accepts(first.uuid) || first.quantity > to.maxStackSize))
		return false;

	if (!second.isEmpty() && (!from.accepts(second.uuid) || second.quantity > from.maxStackSize))
		return false;

	this->touch(from);
	this->touch(to);

	std::swap(first, second);

	this->changed(from);
	if (&from != &to)
		this->changed(to);

	return true;
}

void gamegui::ContainerRegistry::moveAll(Container& from, Container& to, bool mustAll) {
	if (&from == &to)
		return;

	if (mustAll) {
		// Everything or nothing: check with the room of the destination as it is.
		Container probe = to;
		for (const ContainerItem& item : from.slots) {
			if (item.isEmpty())
				continue;

			if (!probe.allowCollect || !probe.accepts(item.uuid))
				return;

			int remaining = item.quantity;
			for (ContainerItem& target : probe.slots) {
				if (remaining <= 0)
					break;

				if (target.isEmpty()) {
					const int added = std::min(probe.maxStackSize, remaining);
					target = ContainerItem{ item.uuid, item.instance, added };
					remaining -= added;
				} else if (target.uuid == item.uuid) {
					const int added = std::min(std::max(probe.maxStackSize - target.quantity, 0), remaining);
					target.quantity += added;
					remaining -= added;
				}
			}

			if (remaining > 0)
				return;
		}
	}

	for (ContainerItem& item : from.slots) {
		if (item.isEmpty() || !from.allowSpend)
			continue;

		const int moved = this->collect(to, item.uuid, item.quantity, false);
		if (moved <= 0)
			continue;

		this->touch(from);
		item.quantity -= moved;
		if (item.quantity <= 0)
			item = ContainerItem();
	}

	this->changed(from);
}

bool gamegui::ContainerRegistry::moveSlot(Container& from, Container& to, int fromSlot, int toSlot) {
	if (fromSlot < 0 || fromSlot >= from.getSize() || toSlot < 0 || toSlot >= to.getSize() || (&from == &to && fromSlot == toSlot))
		return false;

	ContainerItem& source = from.slots[static_cast<size_t>(fromSlot)];
	ContainerItem& target = to.slots[static_cast<size_t>(toSlot)];
	if (source.isEmpty() || !from.allowSpend || !to.allowCollect)
		return false;

	// The same item: the stack joins as far as there is room.
	if (!target.isEmpty() && target.uuid == source.uuid && target.instance == source.instance) {
		const int room = to.maxStackSize - target.quantity;
		const int moved = std::min(std::max(room, 0), source.quantity);
		if (moved <= 0)
			return false;

		this->touch(from);
		this->touch(to);

		target.quantity += moved;
		source.quantity -= moved;
		if (source.quantity <= 0)
			source = ContainerItem();

		this->changed(from);
		if (&from != &to)
			this->changed(to);

		return true;
	}

	return this->swap(from, to, fromSlot, toSlot);
}

bool gamegui::ContainerRegistry::moveToAny(Container& from, int fromSlot, Container& to) {
	if (fromSlot < 0 || fromSlot >= from.getSize() || !from.allowSpend)
		return false;

	ContainerItem& source = from.slots[static_cast<size_t>(fromSlot)];
	if (source.isEmpty())
		return false;

	const int moved = this->collect(to, source.uuid, source.quantity, false);
	if (moved <= 0)
		return false;

	this->touch(from);

	source.quantity -= moved;
	if (source.quantity <= 0)
		source = ContainerItem();

	this->changed(from);
	return true;
}
