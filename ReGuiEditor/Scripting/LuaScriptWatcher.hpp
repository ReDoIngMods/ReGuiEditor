#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace scripting {
	class LuaScriptWatcher {
		struct WatchedFile {
			int64_t known = 0;
			int64_t candidate = 0;
		};

		platform::FileSystem& fileSystem_;
		// The hot reload manager looks from another thread while scripts are loaded on this one.
		mutable std::mutex mutex_;
		std::unordered_map<std::string, LuaScriptWatcher::WatchedFile> files_;
	public:
		explicit LuaScriptWatcher(platform::FileSystem& fileSystem) : fileSystem_(fileSystem) {}

		void watchFile(const std::string& path);
		void clearFiles();

		// Does any watched file differ from what was loaded? Only reads.
		[[nodiscard]] bool hasChanges() const;

		[[nodiscard]] std::vector<std::string> collectChangedFiles();
	};
}
