#pragma once
#include <Base/Signal/Signal.hpp>

#include <chrono>
#include <cstddef>
#include <future>
#include <string>
#include <vector>

namespace base {
	class HotReloadable;

	// Reloads what changed on disk. Looking at the files takes a while when there are many, so it happens on another thread
	// and each update only reloads what that found.
	class HotReloadManager {
		static constexpr std::chrono::milliseconds SCAN_INTERVAL{ 500 };

		std::vector<HotReloadable*> reloadables_;
		std::chrono::steady_clock::time_point lastScan_ = std::chrono::steady_clock::now();

		// The look at the files while it runs, and what it found once it was collected.
		std::future<std::vector<HotReloadable*>> scan_;
		std::vector<HotReloadable*> changed_;

		void addHotReloadable(HotReloadable* reloadable);
		void removeHotReloadable(HotReloadable* reloadable);

		// Waits for the look at the files and keeps what it found.
		void collectScan();

		friend class HotReloadable;
	public:
		// Something was reloaded; carries its name. Emitted on the update thread.
		Signal<const std::string&> onReloaded;

		HotReloadManager() = default;
		~HotReloadManager();

		HotReloadManager(const HotReloadManager&) = delete;
		HotReloadManager& operator=(const HotReloadManager&) = delete;

		// Reloads what the last look found, and starts the next look when it is time. Call it regularly from one thread.
		void update();

		[[nodiscard]] size_t size() const noexcept { return this->reloadables_.size(); }
	};
}
