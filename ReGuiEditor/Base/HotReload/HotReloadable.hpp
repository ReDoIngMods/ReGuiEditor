#pragma once

#include <string>

namespace base {
	class HotReloadManager;

	// Derive from this, say how to tell that the source changed and how to reload it, and the manager does the rest.
	//
	// Construct and destroy it on the thread that calls HotReloadManager::update. hasSourceChanged runs on another thread, so it
	// may only read; reload runs on the update thread and never at the same time as a look at the files.
	//
	// A derived class that has members hasSourceChanged reads must call unregister() first thing in its destructor, because the base
	// destructor runs after those members are gone.
	class HotReloadable {
		HotReloadManager* manager_ = nullptr;
	protected:
		explicit HotReloadable(HotReloadManager& manager);
		virtual ~HotReloadable();

		// Stops the manager from looking at this, and waits for a look that is already running. Safe to call twice.
		void unregister();
	public:
		HotReloadable(const HotReloadable&) = delete;
		HotReloadable& operator=(const HotReloadable&) = delete;

		// Has the source (files, usually) changed since the last reload? Called from the manager's worker thread.
		[[nodiscard]] virtual bool hasSourceChanged() const = 0;

		// Loads the new source. Called on the update thread.
		virtual void reload() = 0;

		// What the user sees when it reloads, e.g. "Style sheets".
		[[nodiscard]] virtual std::string getName() const = 0;
	};
}
