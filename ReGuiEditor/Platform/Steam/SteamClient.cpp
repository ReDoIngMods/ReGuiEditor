#include "SteamClient.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <steam/isteamapps.h>
#include <steam/isteamuser.h>
#include <steam/isteamutils.h>
#include <steam/steam_api.h>
#include <steam/steam_api_common.h>
#include <steam/steamtypes.h>

#include <cstdint>
#include <cstdlib>
#include <vector>


platform::SteamClient::~SteamClient() {
	this->shutdown();
}

bool platform::SteamClient::initialize() {
	_putenv_s("SteamAppId", "387990");
	_putenv_s("SteamNoOverlayUIDrawing", "1");

	SteamErrMsg errorMessage;
	if (SteamAPI_InitEx(&errorMessage) != k_ESteamAPIInitResult_OK) {
		LOG_ERROR(CATEGORY_STEAM, "Failed to initialize the Steam API: {}", errorMessage);
		return false;
	}

	this->initialized_ = true;

	const AppId_t appId = SteamUtils()->GetAppID();
	const uint32_t pathLength = SteamApps()->GetAppInstallDir(appId, nullptr, 0);
	if (pathLength == 0) {
		LOG_ERROR(CATEGORY_STEAM, "Steam did not report an install directory for app {}.", appId);
		return false;
	}

	std::vector<char> buffer(static_cast<size_t>(pathLength) + 1, '\0');
	SteamApps()->GetAppInstallDir(appId, buffer.data(), static_cast<uint32_t>(buffer.size()));

	this->installDirectory_ = buffer.data();
	this->steamId_ = SteamUser()->GetSteamID().ConvertToUint64();

	LOG_INFO(CATEGORY_STEAM, "Steam API initialized. Install directory: {}", this->installDirectory_.string());
	return true;
}

void platform::SteamClient::runCallbacks() {
	SteamAPI_RunCallbacks();
}

void platform::SteamClient::shutdown() {
	if (!this->initialized_)
		return;

	SteamAPI_Shutdown();
	this->initialized_ = false;
}
