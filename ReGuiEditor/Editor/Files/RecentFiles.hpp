#pragma once
#include <Base/Signal/Signal.hpp>

#include <cstddef>
#include <filesystem>
#include <vector>

namespace platform {
	class Config;
}

namespace editor {
	// The layouts that were opened or saved lately, newest first. Kept in the config file.
	class RecentFiles final {
		static constexpr size_t MAX_ENTRIES = 10;

		platform::Config& config_;

		[[nodiscard]] static bool isSamePath(const std::filesystem::path& left, const std::filesystem::path& right);
	public:
		base::Signal<> onChanged; // The list differs from before.

		explicit RecentFiles(platform::Config& config) : config_(config) {}

		[[nodiscard]] std::vector<std::filesystem::path> getEntries() const;

		// Moves the file to the top of the list.
		void add(const std::filesystem::path& path);
		void remove(const std::filesystem::path& path);
		void clear();
	};
}
