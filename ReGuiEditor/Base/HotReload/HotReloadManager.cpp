#include "HotReloadManager.hpp"

#include "HotReloadable.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <utility>
#include <vector>

base::HotReloadManager::~HotReloadManager() {
	this->collectScan();
}

void base::HotReloadManager::addHotReloadable(base::HotReloadable* reloadable) {
	this->reloadables_.push_back(reloadable);
}

void base::HotReloadManager::removeHotReloadable(base::HotReloadable* reloadable) {
	// The look at the files may be reading it, so that has to be over before it goes away.
	this->collectScan();

	std::erase(this->reloadables_, reloadable);
	std::erase(this->changed_, reloadable);
}

void base::HotReloadManager::collectScan() {
	if (!this->scan_.valid())
		return;

	const std::vector<HotReloadable*> found = this->scan_.get();
	for (HotReloadable* reloadable : found) {
		if (std::ranges::find(this->changed_, reloadable) == this->changed_.end())
			this->changed_.push_back(reloadable);
	}
}

void base::HotReloadManager::update() {
	if (this->scan_.valid() && this->scan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
		this->collectScan();

	if (!this->changed_.empty()) {
		// A reload may create or destroy reloadables, so work on a copy.
		const std::vector<HotReloadable*> changed = std::move(this->changed_);
		this->changed_.clear();

		for (HotReloadable* reloadable : changed) {
			if (std::ranges::find(this->reloadables_, reloadable) == this->reloadables_.end())
				continue;

			const std::string name = reloadable->getName();
			reloadable->reload();
			this->onReloaded.emit(name);
		}
	}

	const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	if (this->scan_.valid() || now - this->lastScan_ < SCAN_INTERVAL)
		return;

	this->lastScan_ = now;

	this->scan_ = std::async(std::launch::async, [reloadables = this->reloadables_]() -> std::vector<HotReloadable*> {
		std::vector<HotReloadable*> changed;
		for (HotReloadable* reloadable : reloadables) {
			if (reloadable->hasSourceChanged())
				changed.push_back(reloadable);
		}

		return changed;
	});
}
