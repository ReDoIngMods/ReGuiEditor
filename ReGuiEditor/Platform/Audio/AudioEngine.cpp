#include "AudioEngine.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <algorithm>
#include <format>
#include <optional>

constexpr int MAX_CHANNELS = 128;
constexpr const char* MASTER_BANKS[] = { "Master Bank.bank", "Master Bank.strings.bank" };

platform::AudioEngine::~AudioEngine() {
	this->stop();
}

void platform::AudioEngine::fail(const std::string& error) {
	LOG_WARNING(CATEGORY_AUDIO, "Sound is off: {}", error);
}

void platform::AudioEngine::start() {
	if (this->worker_.joinable())
		return;

	{
		const std::lock_guard<std::mutex> lock(this->mutex_);
		this->isStopping_ = false;
	}

	this->worker_ = std::thread([this]() -> void { this->run(); });
}

void platform::AudioEngine::loadBankFile(const std::filesystem::path& file) {
	fmod::StudioBank* bank = nullptr;
	const std::string path = file.string();

	std::error_code timeError;
	const std::filesystem::file_time_type written = std::filesystem::last_write_time(file, timeError);
	const auto known = this->loadedBanks_.find(file.generic_string());
	if (known != this->loadedBanks_.end()) {
		if (!timeError && known->second.written == written)
			return;

		// The file changed: what FMOD holds of it is out of date.
		static_cast<void>(this->api_.bankUnload(known->second.bank));
		this->loadedBanks_.erase(known);
	}

	const fmod::Result result = this->api_.systemLoadBankFile(this->system_, path.c_str(), fmod::LOAD_BANK_NORMAL, &bank);
	if (result != 0) {
		LOG_WARNING(CATEGORY_AUDIO, "FMOD could not load the bank {} (error {}).", path, result);
		return;
	}

	this->loadedBanks_[file.generic_string()] = { bank, written };
	++this->banksLoaded_;
}

void platform::AudioEngine::run() {
	unsigned headerVersion = 0;
	std::string error;
	if (!this->api_.load(this->gameDirectory_ / "Release", headerVersion, error)) {
		this->fail(error);
		return;
	}

	fmod::Result result = this->api_.systemCreate(&this->system_, headerVersion);
	if (result != 0) {
		this->fail(std::format("FMOD could not create its system (error {}).", result));
		return;
	}

	result = this->api_.systemInitialize(this->system_, MAX_CHANNELS, fmod::INIT_NORMAL, fmod::INIT_NORMAL, nullptr);
	if (result != 0) {
		this->fail(std::format("FMOD could not start (error {}).", result));
		return;
	}

	for (const char* bank : MASTER_BANKS) {
		const std::optional<std::filesystem::path> path = this->fileSystem_.resolve(std::string("$GAME_DATA/Audio/Banks/") + bank);
		if (!path || !std::filesystem::exists(*path)) {
			this->fail(std::format("The game has no bank {}.", bank));
			return;
		}

		this->loadBankFile(*path);
	}

	this->isReady_ = true;
	LOG_INFO(CATEGORY_AUDIO, "FMOD is ready, {} banks loaded.", this->banksLoaded_.load());

	std::unique_lock<std::mutex> lock(this->mutex_);
	while (true) {
		this->wake_.wait(lock, [this]() -> bool { return this->isStopping_ || !this->bankJobs_.empty(); });
		if (this->isStopping_)
			return;

		std::vector<std::filesystem::path> jobs;
		jobs.swap(this->bankJobs_);

		lock.unlock();
		for (const std::filesystem::path& job : jobs)
			this->loadBankFile(job);
		lock.lock();
	}
}

void platform::AudioEngine::stop() {
	this->stopAll();

	{
		const std::lock_guard<std::mutex> lock(this->mutex_);
		this->isStopping_ = true;
	}

	this->wake_.notify_all();
	if (this->worker_.joinable())
		this->worker_.join();

	if (this->system_) {
		static_cast<void>(this->api_.systemRelease(this->system_));
		this->system_ = nullptr;
	}

	this->api_.unload();
	this->isReady_ = false;
}

void platform::AudioEngine::begin(const Scheduled& item) {
	fmod::EventDescription* description = nullptr;
	if (this->api_.systemGetEvent(this->system_, item.event.c_str(), &description) != 0 || !description) {
		if (this->warnedEvents_.insert(item.event).second)
			LOG_WARNING(CATEGORY_AUDIO, "There is no sound event {}.", item.event);

		return;
	}

	fmod::EventInstance* instance = nullptr;
	if (this->api_.eventCreateInstance(description, &instance) != 0 || !instance)
		return;

	static_cast<void>(this->api_.instanceSetVolume(instance, this->volume_));
	for (const auto& [name, value] : item.parameters)
		this->applyParameter(instance, item.event, name, value);

	// The position is set before the start: set after it, an event whose samples are not loaded yet starts at its beginning, late (the game's own banks load
	// their samples with the bank, so this does not happen there).
	if (item.startSeconds > 0.0f)
		static_cast<void>(this->api_.instanceSetTimelinePosition(instance, static_cast<int>(item.startSeconds * 1000.0f)));

	if (this->api_.instanceStart(instance) != 0) {
		static_cast<void>(this->api_.instanceRelease(instance));
		return;
	}

	this->voices_.push_back(Voice{ item.handle, instance, item.event });
}

void platform::AudioEngine::applyParameter(fmod::EventInstance* instance, const std::string& event, const std::string& name, float value) {
	if (this->api_.instanceSetParameterByName(instance, name.c_str(), value, 0) != 0 && this->warnedParameters_.insert(event + "|" + name).second)
		LOG_WARNING(CATEGORY_AUDIO, "The sound event {} has no parameter {}.", event, name);
}

void platform::AudioEngine::release(Voice& voice, bool immediate) {
	static_cast<void>(this->api_.instanceStop(voice.instance, immediate ? fmod::STOP_IMMEDIATE : fmod::STOP_ALLOWFADEOUT));
	static_cast<void>(this->api_.instanceRelease(voice.instance));
	voice.instance = nullptr;
}

void platform::AudioEngine::update() {
	if (!this->isReady_)
		return;

	if (!this->hasAppliedGlobalParameters_) {
		this->hasAppliedGlobalParameters_ = true;
		for (const auto& [name, value] : this->globalParameters_)
			static_cast<void>(this->api_.systemSetParameterByName(this->system_, name.c_str(), value, 0));
	}

	const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	for (size_t index = 0; index < this->scheduled_.size();) {
		if (this->scheduled_[index].due > now) {
			++index;
			continue;
		}

		const Scheduled item = std::move(this->scheduled_[index]);
		this->scheduled_.erase(this->scheduled_.begin() + static_cast<std::ptrdiff_t>(index));
		this->begin(item);
	}

	std::erase_if(this->voices_, [this](Voice& voice) -> bool {
		int state = fmod::PLAYBACK_STOPPED;
		if (this->api_.instanceGetPlaybackState(voice.instance, &state) == 0 && state != fmod::PLAYBACK_STOPPED)
			return false;

		static_cast<void>(this->api_.instanceRelease(voice.instance));
		return true;
	});

	static_cast<void>(this->api_.systemUpdate(this->system_));
}

uint64_t platform::AudioEngine::play(const std::string& eventPath, const std::unordered_map<std::string, float>& parameters, float delaySeconds, bool force, float startSeconds) {
	if (!this->isEnabled_ || (!this->isActive_ && !force) || !this->isReady_)
		return 0;

	Scheduled item;
	item.handle = this->nextHandle_++;
	item.event = eventPath;
	item.startSeconds = startSeconds;
	item.parameters = parameters;
	item.due = std::chrono::steady_clock::now() + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(std::max(0.0f, delaySeconds)));

	if (delaySeconds <= 0.0f)
		this->begin(item);
	else
		this->scheduled_.push_back(item);

	return item.handle;
}

void platform::AudioEngine::preloadEvent(const std::string& eventPath) {
	if (!this->isReady_ || !this->preloadedEvents_.insert(eventPath).second)
		return;

	fmod::EventDescription* description = nullptr;
	if (this->api_.systemGetEvent(this->system_, eventPath.c_str(), &description) == 0 && description)
		static_cast<void>(this->api_.eventLoadSampleData(description));
}

void platform::AudioEngine::setParameter(uint64_t handle, const std::string& name, float value) {
	if (handle == 0 || !this->isReady_)
		return;

	for (Scheduled& item : this->scheduled_) {
		if (item.handle == handle)
			item.parameters[name] = value;
	}

	for (const Voice& voice : this->voices_) {
		if (voice.handle == handle)
			this->applyParameter(voice.instance, voice.event, name, value);
	}
}

void platform::AudioEngine::stop(uint64_t handle, bool immediate) {
	if (handle == 0 || !this->isReady_)
		return;

	std::erase_if(this->scheduled_, [handle](const Scheduled& item) -> bool { return item.handle == handle; });

	std::erase_if(this->voices_, [&](Voice& voice) -> bool {
		if (voice.handle != handle)
			return false;

		this->release(voice, immediate);
		return true;
	});
}

void platform::AudioEngine::stopAll() {
	this->scheduled_.clear();

	if (!this->isReady_)
		return;

	for (Voice& voice : this->voices_)
		this->release(voice, true);

	this->voices_.clear();
}

bool platform::AudioEngine::isPlaying(uint64_t handle) const {
	if (handle == 0)
		return false;

	const auto isHandle = [handle](const auto& entry) -> bool { return entry.handle == handle; };
	return std::any_of(this->voices_.begin(), this->voices_.end(), isHandle) || std::any_of(this->scheduled_.begin(), this->scheduled_.end(), isHandle);
}

void platform::AudioEngine::loadBanks(const std::filesystem::path& directory) {
	std::error_code error;
	if (!std::filesystem::is_directory(directory, error))
		return;

	// A bank that is loaded again has new events, so what was noted of the old ones is void.
	this->preloadedEvents_.clear();
	this->warnedEvents_.clear();

	std::vector<std::filesystem::path> files;
	for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(directory, error)) {
		if (entry.is_regular_file() && entry.path().extension() == ".bank")
			files.push_back(entry.path());
	}

	std::ranges::sort(files);

	{
		const std::lock_guard<std::mutex> lock(this->mutex_);
		if (files.empty())
			return;

		this->bankJobs_.insert(this->bankJobs_.end(), files.begin(), files.end());
	}

	this->wake_.notify_all();
}

void platform::AudioEngine::setEnabled(bool enabled) {
	this->isEnabled_ = enabled;

	if (!enabled)
		this->stopAll();
}

void platform::AudioEngine::setVolume(float volume) {
	this->volume_ = std::clamp(volume, 0.0f, 1.0f);

	if (!this->isReady_)
		return;

	for (const Voice& voice : this->voices_)
		static_cast<void>(this->api_.instanceSetVolume(voice.instance, this->volume_));
}

void platform::AudioEngine::setActive(bool active) {
	this->isActive_ = active;

	if (!active)
		this->stopAll();
}

void platform::AudioEngine::setGlobalParameter(const std::string& name, float value) {
	this->globalParameters_[name] = value;

	if (!this->isReady_) {
		this->hasAppliedGlobalParameters_ = false;
		return;
	}

	if (this->api_.systemSetParameterByName(this->system_, name.c_str(), value, 0) != 0)
		LOG_WARNING(CATEGORY_AUDIO, "FMOD has no global parameter {}.", name);
}

float platform::AudioEngine::getGlobalParameter(const std::string& name) const {
	float value = 0.0f;
	if (this->isReady_ && this->api_.systemGetParameterByName(this->system_, name.c_str(), &value, nullptr) == 0)
		return value;

	const auto found = this->globalParameters_.find(name);
	return found == this->globalParameters_.end() ? 0.0f : found->second;
}
