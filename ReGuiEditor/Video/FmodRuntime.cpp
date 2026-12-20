#include "FmodRuntime.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Windows.h>
#pragma comment(lib, "version.lib")

#include <memory>
#include <type_traits>
#include <vector>

namespace {
	// FMOD's C API as the game's fmod.dll 2.02.05 exports it. Handles are opaque; results are 0 on success.
	constexpr int FMOD_OK = 0;
	constexpr int OUTPUTTYPE_NOSOUND = 2;
	constexpr unsigned int STUDIO_INIT_SYNCHRONOUS_UPDATE = 4;
	constexpr unsigned int INIT_NORMAL = 0;
	constexpr unsigned int LOAD_BANK_NORMAL = 0;
	constexpr unsigned int MODE_DEFAULT = 0;

	using Handle = void*;

	std::string toAnsi(const std::filesystem::path& path) {
		const std::wstring wide = path.wstring();
		if (wide.empty())
			return {};

		const int size = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
		std::string text(static_cast<size_t>(size), '\0');
		WideCharToMultiByte(CP_ACP, 0, wide.c_str(), static_cast<int>(wide.size()), text.data(), size, nullptr, nullptr);
		return text;
	}

	// 0x00020205 for FMOD 2.2.5
	unsigned int readHeaderVersion(const std::filesystem::path& dll) {
		DWORD handle = 0;
		const DWORD size = GetFileVersionInfoSizeW(dll.c_str(), &handle);
		if (size == 0)
			return 0;

		std::vector<char> data(size);
		if (!GetFileVersionInfoW(dll.c_str(), 0, size, data.data()))
			return 0;

		VS_FIXEDFILEINFO* info = nullptr;
		UINT length = 0;
		if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) || !info)
			return 0;

		// The game's DLLs say 0.2.2.5 for FMOD 2.2.5 (the build number is not part of the four numbers); a normal 2.2.5.x is read as it is.
		unsigned int major = HIWORD(info->dwFileVersionMS);
		unsigned int minor = LOWORD(info->dwFileVersionMS);
		unsigned int patch = HIWORD(info->dwFileVersionLS);
		if (major == 0) {
			major = minor;
			minor = patch;
			patch = LOWORD(info->dwFileVersionLS);
		}
		return (major << 16) | (minor << 8) | patch;
	}
}

struct video::FmodRuntime::Api {
	int (*systemCreate)(Handle*, unsigned int) = nullptr;
	int (*systemGetCore)(Handle, Handle*) = nullptr;
	int (*systemInitialize)(Handle, int, unsigned int, unsigned int, void*) = nullptr;
	int (*systemLoadBankFile)(Handle, const char*, unsigned int, Handle*) = nullptr;
	int (*systemGetEvent)(Handle, const char*, Handle*) = nullptr;
	int (*systemUpdate)(Handle) = nullptr;
	int (*systemRelease)(Handle) = nullptr;
	int (*eventGetLength)(Handle, int*) = nullptr;
	int (*coreSetOutput)(Handle, int) = nullptr;
	int (*coreCreateSound)(Handle, const char*, unsigned int, void*, Handle*) = nullptr;
	int (*corePlaySound)(Handle, Handle, Handle, int, Handle*) = nullptr;
	int (*soundRelease)(Handle) = nullptr;
	int (*channelStop)(Handle) = nullptr;
	int (*channelIsPlaying)(Handle, int*) = nullptr;
};

video::FmodRuntime::~FmodRuntime() {
	this->stopPreview();
	if (this->previewSystem_ && this->api_)
		this->api_->systemRelease(this->previewSystem_);

	delete this->api_;
}

bool video::FmodRuntime::load() {
	if (this->api_)
		return true;

	if (!this->loadError_.empty())
		return false;

	const std::filesystem::path release = this->installDirectory_ / "Release";
	this->coreDll_ = LoadLibraryW((release / "fmod.dll").c_str());
	this->studioDll_ = LoadLibraryW((release / "fmodstudio.dll").c_str());
	if (!this->coreDll_ || !this->studioDll_) {
		this->loadError_ = "The game's FMOD libraries were not found in " + release.string();
		return false;
	}

	this->headerVersion_ = readHeaderVersion(release / "fmodstudio.dll");
	if (this->headerVersion_ == 0) {
		this->loadError_ = "Could not read the version of the game's FMOD";
		return false;
	}

	auto api = std::make_unique<Api>();
	bool complete = true;
	const auto bind = [&](auto& function, void* library, const char* name) -> void {
		function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(GetProcAddress(static_cast<HMODULE>(library), name));
		complete = complete && function != nullptr;
	};

	bind(api->systemCreate, this->studioDll_, "FMOD_Studio_System_Create");
	bind(api->systemGetCore, this->studioDll_, "FMOD_Studio_System_GetCoreSystem");
	bind(api->systemInitialize, this->studioDll_, "FMOD_Studio_System_Initialize");
	bind(api->systemLoadBankFile, this->studioDll_, "FMOD_Studio_System_LoadBankFile");
	bind(api->systemGetEvent, this->studioDll_, "FMOD_Studio_System_GetEvent");
	bind(api->systemUpdate, this->studioDll_, "FMOD_Studio_System_Update");
	bind(api->systemRelease, this->studioDll_, "FMOD_Studio_System_Release");
	bind(api->eventGetLength, this->studioDll_, "FMOD_Studio_EventDescription_GetLength");
	bind(api->coreSetOutput, this->coreDll_, "FMOD_System_SetOutput");
	bind(api->coreCreateSound, this->coreDll_, "FMOD_System_CreateSound");
	bind(api->corePlaySound, this->coreDll_, "FMOD_System_PlaySound");
	bind(api->soundRelease, this->coreDll_, "FMOD_Sound_Release");
	bind(api->channelStop, this->coreDll_, "FMOD_Channel_Stop");
	bind(api->channelIsPlaying, this->coreDll_, "FMOD_Channel_IsPlaying");

	if (!complete) {
		this->loadError_ = "The game's FMOD does not have the functions the editor needs";
		return false;
	}

	this->api_ = api.release();
	return true;
}

video::ValidateResult video::FmodRuntime::validateBank(const std::filesystem::path& bankPath, const std::filesystem::path& stringsBankPath, const std::string& eventPath) {
	ValidateResult result;
	if (!this->load()) {
		result.error = this->loadError_;
		return result;
	}

	Handle system = nullptr;
	int code = this->api_->systemCreate(&system, this->headerVersion_);
	if (code != FMOD_OK || !system) {
		result.error = "Could not start FMOD (create: error " + std::to_string(code) + ", header version " + std::to_string(this->headerVersion_) + ")";
		return result;
	}

	Handle core = nullptr;
	code = this->api_->systemGetCore(system, &core);
	if (code == FMOD_OK)
		code = this->api_->coreSetOutput(core, OUTPUTTYPE_NOSOUND);

	if (code == FMOD_OK)
		code = this->api_->systemInitialize(system, 32, STUDIO_INIT_SYNCHRONOUS_UPDATE, INIT_NORMAL, nullptr);

	if (code != FMOD_OK) {
		this->api_->systemRelease(system);
		result.error = "Could not start FMOD (error " + std::to_string(code) + ")";
		return result;
	}

	const std::filesystem::path banks = this->installDirectory_ / "Data" / "Audio" / "Banks";
	const std::filesystem::path files[] = { banks / "Master Bank.bank", banks / "Master Bank.strings.bank", bankPath, stringsBankPath };
	for (const std::filesystem::path& file : files) {
		Handle bank = nullptr;
		const int code = this->api_->systemLoadBankFile(system, toAnsi(file).c_str(), LOAD_BANK_NORMAL, &bank);
		if (code != FMOD_OK) {
			result.error = "FMOD could not load " + file.filename().string() + " (error " + std::to_string(code) + ")";
			this->api_->systemRelease(system);
			return result;
		}
	}

	result.loaded = true;
	Handle description = nullptr;
	if (this->api_->systemGetEvent(system, eventPath.c_str(), &description) == FMOD_OK && description) {
		result.eventFound = true;
		int milliseconds = 0;
		if (this->api_->eventGetLength(description, &milliseconds) == FMOD_OK)
			result.lengthSeconds = milliseconds / 1000.0;
	} else {
		result.error = "FMOD does not find the event " + eventPath;
	}

	this->api_->systemRelease(system);
	return result;
}

bool video::FmodRuntime::previewWav(const std::filesystem::path& path, std::string& error) {
	this->stopPreview();
	if (!this->load()) {
		error = this->loadError_;
		return false;
	}

	if (!this->previewSystem_) {
		if (this->api_->systemCreate(&this->previewSystem_, this->headerVersion_) != FMOD_OK || this->api_->systemGetCore(this->previewSystem_, &this->previewCore_) != FMOD_OK || this->api_->systemInitialize(this->previewSystem_, 8, 0, INIT_NORMAL, nullptr) != FMOD_OK) {
			if (this->previewSystem_)
				this->api_->systemRelease(this->previewSystem_);

			this->previewSystem_ = nullptr;
			error = "Could not start FMOD";
			return false;
		}
	}

	if (this->api_->coreCreateSound(this->previewCore_, toAnsi(path).c_str(), MODE_DEFAULT, nullptr, &this->previewSound_) != FMOD_OK || this->api_->corePlaySound(this->previewCore_, this->previewSound_, nullptr, 0, &this->previewChannel_) != FMOD_OK) {
		this->stopPreview();
		error = "FMOD could not play " + path.filename().string();
		return false;
	}

	LOG_INFO(CATEGORY_VIDEO, "FMOD preview started");
	return true;
}

void video::FmodRuntime::stopPreview() {
	if (!this->api_)
		return;

	if (this->previewChannel_) {
		this->api_->channelStop(this->previewChannel_);
		this->previewChannel_ = nullptr;
	}

	if (this->previewSound_) {
		this->api_->soundRelease(this->previewSound_);
		this->previewSound_ = nullptr;
	}
}

bool video::FmodRuntime::isPreviewPlaying() {
	if (!this->api_ || !this->previewChannel_)
		return false;

	int playing = 0;
	if (this->api_->channelIsPlaying(this->previewChannel_, &playing) != FMOD_OK || !playing) {
		this->stopPreview();
		return false;
	}

	return true;
}

void video::FmodRuntime::update() {
	if (this->api_ && this->previewSystem_)
		this->api_->systemUpdate(this->previewSystem_);
}
