#pragma once
#include <cstdint>
#include <filesystem>

namespace platform {
	class FileSystem;
	class SteamClient;

	struct StandardPaths {
		[[nodiscard]] static bool getUserProfileDirectory(uint64_t steamId, std::filesystem::path& outputDirectory);
	};

	// Mounts the engine, user and game data directories.
	[[nodiscard]] bool mountStandardPaths(FileSystem& fileSystem, const SteamClient& steam);
}
