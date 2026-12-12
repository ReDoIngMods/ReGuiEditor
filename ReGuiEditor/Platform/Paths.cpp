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

bool platform::mountStandardPaths(platform::FileSystem& fileSystem, const platform::SteamClient& steam) {
	std::filesystem::path userProfile;
	if (!StandardPaths::getUserProfileDirectory(steam.getSteamId(), userProfile)) {
		LOG_ERROR(CATEGORY_PATHS, "Failed to resolve the roaming AppData directory.");
		return false;
	}

	const std::filesystem::path& gameRoot = steam.getInstallDirectory();

	(void)fileSystem.mount("$RGE_DATA", "../Data");
	(void)fileSystem.mount("$RGE_CACHE_DATA", "../Cache");
	(void)fileSystem.mount("$RGE_USER_DATA", userProfile);
	(void)fileSystem.mount("$GAME_DATA", gameRoot / "Data");
	(void)fileSystem.mount("$CHALLENGE_DATA", gameRoot / "ChallengeData");
	(void)fileSystem.mount("$PARTICLE_EDITOR_DATA", gameRoot / "ParticleEditorData");
	(void)fileSystem.mount("$SURVIVAL_DATA", gameRoot / "Survival");

	return true;
}
