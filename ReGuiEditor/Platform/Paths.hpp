#pragma once
#include <cstdint>
#include <filesystem>

namespace platform {
	class FileSystem;
	class SteamClient;

	struct StandardPaths {
		[[nodiscard]] static bool getUserProfileDirectory(uint64_t steamId, std::filesystem::path& outputDirectory);

		// The directory that holds Data and Cache: the closest one above the executable that has a Data folder, or `..` if there is none.
		[[nodiscard]] static std::filesystem::path findEngineRoot();
	};

	// Mounts the engine, user and game data directories.
	[[nodiscard]] bool mountStandardPaths(FileSystem& fileSystem, const SteamClient& steam);
}
