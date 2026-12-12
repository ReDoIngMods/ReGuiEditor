#include "Paths.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>
#include <Platform/Steam/SteamClient.hpp>

#include <ShlObj_core.h>
#include <Windows.h>

#include <KnownFolders.h>

#include <cstdint>
#include <filesystem>
#include <format>

bool platform::StandardPaths::getUserProfileDirectory(uint64_t steamId, std::filesystem::path& outputDirectory) {
	PWSTR roamingAppData = nullptr;
	if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roamingAppData)))
		return false;

	outputDirectory = std::filesystem::path(roamingAppData) / "Axolot Games" / "Scrap Mechanic" / "User" / std::format("User_{}", steamId);
	CoTaskMemFree(roamingAppData);
	return true;
}

std::filesystem::path platform::StandardPaths::findEngineRoot() {
	wchar_t modulePath[MAX_PATH] = {};
	const DWORD length = GetModuleFileNameW(nullptr, modulePath, MAX_PATH);

	// The data lies next to the build output directories, however deep the executable is and whatever the working directory is.
	if (length > 0 && length < MAX_PATH) {
		for (std::filesystem::path directory = std::filesystem::path(modulePath).parent_path(); directory.has_parent_path() && directory != directory.parent_path(); directory = directory.parent_path()) {
			std::error_code error;
			if (std::filesystem::is_directory(directory / "Data" / "Fonts", error))
				return directory;
		}
	}

	return std::filesystem::path("..");
}

bool platform::mountStandardPaths(platform::FileSystem& fileSystem, const platform::SteamClient& steam) {
	std::filesystem::path userProfile;
	if (!StandardPaths::getUserProfileDirectory(steam.getSteamId(), userProfile)) {
		LOG_ERROR(CATEGORY_PATHS, "Failed to resolve the roaming AppData directory.");
		return false;
	}

	const std::filesystem::path& gameRoot = steam.getInstallDirectory();

	const std::filesystem::path engineRoot = StandardPaths::findEngineRoot();
	(void)fileSystem.mount("$RGE_DATA", engineRoot / "Data");
	(void)fileSystem.mount("$RGE_CACHE_DATA", engineRoot / "Cache");
	(void)fileSystem.mount("$RGE_USER_DATA", userProfile);
	(void)fileSystem.mount("$GAME_DATA", gameRoot / "Data");
	(void)fileSystem.mount("$CHALLENGE_DATA", gameRoot / "ChallengeData");
	(void)fileSystem.mount("$PARTICLE_EDITOR_DATA", gameRoot / "ParticleEditorData");
	(void)fileSystem.mount("$SURVIVAL_DATA", gameRoot / "Survival");

	return true;
}
