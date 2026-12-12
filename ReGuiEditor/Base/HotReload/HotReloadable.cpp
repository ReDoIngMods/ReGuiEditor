#include "HotReloadable.hpp"

#include "HotReloadManager.hpp"

base::HotReloadable::HotReloadable(base::HotReloadManager& manager) : manager_(&manager) {
	this->manager_->addHotReloadable(this);
}

base::HotReloadable::~HotReloadable() {
	this->unregister();
}

void base::HotReloadable::unregister() {
	if (!this->manager_)
		return;

	this->manager_->removeHotReloadable(this);
	this->manager_ = nullptr;
}
