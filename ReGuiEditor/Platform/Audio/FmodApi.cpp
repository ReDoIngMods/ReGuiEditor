#include "FmodApi.hpp"

#include <Windows.h>

#include <format>
#include <vector>

#pragma comment(lib, "version.lib")

// The version of a DLL as FMOD writes it into its header version: 0.2.2.5 is 0x00020205.
[[nodiscard]] static bool readHeaderVersion(const std::filesystem::path& file, unsigned& headerVersion) {
	DWORD handle = 0;
	const DWORD size = GetFileVersionInfoSizeW(file.c_str(), &handle);
	if (size == 0)
		return false;

	std::vector<char> data(size);
	if (!GetFileVersionInfoW(file.c_str(), 0, size, data.data()))
		return false;

	VS_FIXEDFILEINFO* info = nullptr;
	UINT length = 0;
	if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<LPVOID*>(&info), &length) || !info)
		return false;

	headerVersion = ((info->dwFileVersionMS & 0xFFFF) << 16) | ((info->dwFileVersionLS >> 16) << 8) | (info->dwFileVersionLS & 0xFFFF);
	return true;
}

template <typename Function>
[[nodiscard]] static bool bind(void* library, const char* name, Function& function, std::string& error) {
	function = reinterpret_cast<Function>(GetProcAddress(static_cast<HMODULE>(library), name));
	if (function)
		return true;

	error = std::format("fmodstudio.dll has no {}.", name);
	return false;
}

bool platform::fmod::Api::load(const std::filesystem::path& releaseDirectory, unsigned& headerVersion, std::string& error) {
	const std::filesystem::path fmodPath = releaseDirectory / "fmod.dll";
	const std::filesystem::path studioPath = releaseDirectory / "fmodstudio.dll";

	if (!readHeaderVersion(studioPath, headerVersion)) {
		error = std::format("Could not read the version of {}.", studioPath.string());
		return false;
	}

	this->fmodLibrary = LoadLibraryExW(fmodPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
	if (!this->fmodLibrary) {
		error = std::format("Could not load {} (error {}).", fmodPath.string(), GetLastError());
		return false;
	}

	this->studioLibrary = LoadLibraryExW(studioPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
	if (!this->studioLibrary) {
		error = std::format("Could not load {} (error {}).", studioPath.string(), GetLastError());
		this->unload();
		return false;
	}

	const bool isBound =
		bind(this->studioLibrary, "FMOD_Studio_System_Create", this->systemCreate, error) &&
		bind(this->studioLibrary, "FMOD_Studio_System_Initialize", this->systemInitialize, error) &&
		bind(this->studioLibrary, "FMOD_Studio_System_Update", this->systemUpdate, error) &&
		bind(this->studioLibrary, "FMOD_Studio_System_Release", this->systemRelease, error) &&
		bind(this->studioLibrary, "FMOD_Studio_System_SetParameterByName", this->systemSetParameterByName, error) &&
		bind(this->studioLibrary, "FMOD_Studio_System_GetParameterByName", this->systemGetParameterByName, error) &&
		bind(this->studioLibrary, "FMOD_Studio_System_LoadBankFile", this->systemLoadBankFile, error) &&
		bind(this->studioLibrary, "FMOD_Studio_Bank_Unload", this->bankUnload, error) &&
		bind(this->studioLibrary, "FMOD_Studio_System_GetEvent", this->systemGetEvent, error) &&
		bind(this->studioLibrary, "FMOD_Studio_EventDescription_CreateInstance", this->eventCreateInstance, error) &&
		bind(this->studioLibrary, "FMOD_Studio_EventInstance_Start", this->instanceStart, error) &&
		bind(this->studioLibrary, "FMOD_Studio_EventInstance_Stop", this->instanceStop, error) &&
		bind(this->studioLibrary, "FMOD_Studio_EventInstance_Release", this->instanceRelease, error) &&
		bind(this->studioLibrary, "FMOD_Studio_EventInstance_SetVolume", this->instanceSetVolume, error) &&
		bind(this->studioLibrary, "FMOD_Studio_EventInstance_SetParameterByName", this->instanceSetParameterByName, error) &&
		bind(this->studioLibrary, "FMOD_Studio_EventInstance_GetPlaybackState", this->instanceGetPlaybackState, error) &&
		bind(this->studioLibrary, "FMOD_Studio_EventInstance_SetTimelinePosition", this->instanceSetTimelinePosition, error) &&
		bind(this->studioLibrary, "FMOD_Studio_EventDescription_LoadSampleData", this->eventLoadSampleData, error);

	if (!isBound)
		this->unload();

	return isBound;
}

void platform::fmod::Api::unload() {
	if (this->studioLibrary)
		FreeLibrary(static_cast<HMODULE>(this->studioLibrary));

	if (this->fmodLibrary)
		FreeLibrary(static_cast<HMODULE>(this->fmodLibrary));

	*this = Api();
}
