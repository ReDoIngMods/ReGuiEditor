#pragma once
#include <filesystem>
#include <string>

namespace platform::fmod {
	// The game's FMOD is loaded at run time, so only what the editor uses is declared here, with the signatures of the C API.
	struct StudioSystem;
	struct StudioBank;
	struct EventDescription;
	struct EventInstance;

	using Result = int; // 0 is FMOD_OK

	constexpr unsigned STOP_ALLOWFADEOUT = 0;
	constexpr unsigned STOP_IMMEDIATE = 1;
	constexpr int PLAYBACK_PLAYING = 0;
	constexpr int PLAYBACK_STOPPED = 2;
	constexpr unsigned INIT_NORMAL = 0;
	constexpr unsigned LOAD_BANK_NORMAL = 0;

	struct Api final {
		void* fmodLibrary = nullptr;
		void* studioLibrary = nullptr;

		Result (*systemCreate)(StudioSystem**, unsigned headerVersion) = nullptr;
		Result (*systemInitialize)(StudioSystem*, int maxChannels, unsigned studioFlags, unsigned flags, void* extraDriverData) = nullptr;
		Result (*systemUpdate)(StudioSystem*) = nullptr;
		Result (*systemRelease)(StudioSystem*) = nullptr;
		Result (*systemSetParameterByName)(StudioSystem*, const char* name, float value, int ignoreSeekSpeed) = nullptr;
		Result (*systemGetParameterByName)(StudioSystem*, const char* name, float* value, float* finalValue) = nullptr;
		Result (*systemLoadBankFile)(StudioSystem*, const char* fileName, unsigned flags, StudioBank**) = nullptr;
		Result (*bankUnload)(StudioBank*) = nullptr;
		Result (*systemGetEvent)(StudioSystem*, const char* path, EventDescription**) = nullptr;
		Result (*eventCreateInstance)(EventDescription*, EventInstance**) = nullptr;
		Result (*instanceStart)(EventInstance*) = nullptr;
		Result (*instanceStop)(EventInstance*, unsigned mode) = nullptr;
		Result (*instanceRelease)(EventInstance*) = nullptr;
		Result (*instanceSetVolume)(EventInstance*, float) = nullptr;
		Result (*instanceSetParameterByName)(EventInstance*, const char* name, float value, int ignoreSeekSpeed) = nullptr;
		Result (*instanceGetPlaybackState)(EventInstance*, int* state) = nullptr;
		Result (*instanceSetTimelinePosition)(EventInstance*, int milliseconds) = nullptr;
		Result (*eventLoadSampleData)(EventDescription*) = nullptr;

		// Loads fmod.dll and fmodstudio.dll from `releaseDirectory`. `headerVersion` is the version of the DLL, which FMOD checks against its own.
		[[nodiscard]] bool load(const std::filesystem::path& releaseDirectory, unsigned& headerVersion, std::string& error);

		void unload();
	};
}
