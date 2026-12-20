#pragma once
#include "FmodApi.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace platform {
	class FileSystem;

	// Plays the game's sounds through the game's own FMOD. Loading happens on a worker thread; everything else is called from the editor's thread.
	class AudioEngine final {
		struct Voice {
			uint64_t handle = 0;
			fmod::EventInstance* instance = nullptr;
			std::string event;
		};

		struct Scheduled {
			uint64_t handle = 0;
			std::string event;
			float startSeconds = 0.0f;
			std::unordered_map<std::string, float> parameters;
			std::chrono::steady_clock::time_point due;
		};

		FileSystem& fileSystem_;
		std::filesystem::path gameDirectory_;

		std::thread worker_;
		std::mutex mutex_; // Guards the bank jobs, the error and the stop flag
		std::condition_variable wake_;
		bool isStopping_ = false;
		std::vector<std::filesystem::path> bankJobs_;
		struct LoadedBank {
			fmod::StudioBank* bank = nullptr;
			std::filesystem::file_time_type written;
		};
		std::unordered_map<std::string, LoadedBank> loadedBanks_; // Worker thread only.

		std::atomic<bool> isReady_ = false;
		std::atomic<bool> isEnabled_ = false;
		std::atomic<bool> isActive_ = false;
		std::atomic<float> volume_ = 0.6f;
		std::atomic<size_t> banksLoaded_ = 0;

		fmod::Api api_;
		fmod::StudioSystem* system_ = nullptr;

		uint64_t nextHandle_ = 1;
		std::vector<Voice> voices_;
		std::vector<Scheduled> scheduled_;
		std::unordered_set<std::string> warnedEvents_;
		std::unordered_set<std::string> warnedParameters_;
		std::unordered_set<std::string> preloadedEvents_;
		std::unordered_map<std::string, float> globalParameters_; // What scripts set; FMOD gets them once it is ready
		bool hasAppliedGlobalParameters_ = true;

		void run();
		void fail(const std::string& error);
		void loadBankFile(const std::filesystem::path& file);
		void begin(const Scheduled& item);
		void release(Voice& voice, bool immediate);
		void applyParameter(fmod::EventInstance* instance, const std::string& event, const std::string& name, float value);
	public:
		AudioEngine(FileSystem& fileSystem, std::filesystem::path gameDirectory) : fileSystem_(fileSystem), gameDirectory_(std::move(gameDirectory)) {}
		~AudioEngine();

		AudioEngine(const AudioEngine&) = delete;
		AudioEngine& operator=(const AudioEngine&) = delete;
		AudioEngine(AudioEngine&&) = delete;
		AudioEngine& operator=(AudioEngine&&) = delete;

		// Loads FMOD and the game's master bank in the background. Does nothing when it already started.
		void start();

		// Stops every sound, joins the worker and shuts FMOD down.
		void stop();

		// Starts what is due and removes what has finished; every pulse of the editor.
		void update();

		// Plays an event after `delaySeconds`. 0 when sound is off, no Test Mode is open (unless `force`), or FMOD is not ready.
		// `startSeconds` starts the event that far into its timeline.
		[[nodiscard]] uint64_t play(const std::string& eventPath, const std::unordered_map<std::string, float>& parameters, float delaySeconds, bool force = false, float startSeconds = 0.0f);

		// Sets a parameter of the event of a sound that is playing or waiting to start.
		void setParameter(uint64_t handle, const std::string& name, float value);

		// Loads the samples of an event now, once, so that playing it later starts at once instead of after the samples are read.
		void preloadEvent(const std::string& eventPath);

		void stop(uint64_t handle, bool immediate);
		void stopAll();
		[[nodiscard]] bool isPlaying(uint64_t handle) const;

		// Loads every bank in the folder that is new or was written since it was loaded (a converted video's soundtrack, converted again). The folder of a mod: Data/Audio/Banks.
		void loadBanks(const std::filesystem::path& directory);

		// The parameters that all of FMOD shares, like the ones of the game's mixer. Set before FMOD is ready, they are applied when it is.
		void setGlobalParameter(const std::string& name, float value);
		[[nodiscard]] float getGlobalParameter(const std::string& name) const;

		void setEnabled(bool enabled);
		void setVolume(float volume);
		void setActive(bool active);

		[[nodiscard]] bool isEnabled() const { return this->isEnabled_; }
		[[nodiscard]] bool isActive() const { return this->isActive_; }
		[[nodiscard]] bool isReady() const { return this->isReady_; }
	};
}
