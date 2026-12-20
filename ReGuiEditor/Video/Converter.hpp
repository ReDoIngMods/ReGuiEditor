#pragma once
#include "VideoTypes.hpp"

#include <Base/Cache/ICache.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace video {
	struct AudioResult {
		std::string wav; // Virtual path of the exported wav; empty when there is none.
		std::string bankPath; // Virtual path of the .bank; empty when no bank was made.
		bool banksBuilt = false;
		std::string effect;
	};

	struct ConvertResult {
		int width = 0;
		int height = 0;
		int frames = 0; // Output ticks.
		int uniqueFrames = 0;
		int sheets = 0;
		int keyFrames = 0; // Unique frames stored whole (I-frames).
		int patchFrames = 0; // Unique frames stored as the cells that changed since the frame before (P-frames).
		int64_t totalBytes = 0;
		double estimatedVramMiB = 0.0;
		std::map<std::string, int> formatCounts;
		float ssimMin = 1.0f;
		float ssimMean = 1.0f;
		int misses = 0;
		double seconds = 0.0;
		bool hardwareDecode = false;
		AudioResult audio;
		std::vector<std::string> warnings;
	};

	struct ConvertProgress {
		std::string state = "idle"; // "idle" | "running" | "done" | "error" | "cancelled"
		std::string stage;
		std::string error;
		int framesDone = 0;
		int framesTotal = 0;
		int uniqueFrames = 0;
		int64_t bytesWritten = 0;
		double etaSeconds = 0.0;
		std::vector<std::string> warnings;
		ConvertResult result; // Valid when state == "done".
	};

	// One conversion, run on its own thread.
	class Converter {
		platform::FileSystem& fileSystem_;
		base::ICache& cache_;

		mutable std::mutex mutex_;
		ConvertProgress progress_;
		std::atomic<bool> cancel_{ false };
		std::thread thread_;

		void run(ConvertSettings settings);
		static inline std::function<void(const std::string&)> finishedHandler_;
		void update(const std::function<void(ConvertProgress&)>& change);
	public:
		Converter(platform::FileSystem& fileSystem, base::ICache& cache) : fileSystem_(fileSystem), cache_(cache) {}
		~Converter();

		Converter(const Converter&) = delete;
		Converter& operator=(const Converter&) = delete;

		// False (with `error` set) when the settings are unusable.
		[[nodiscard]] bool start(const ConvertSettings& settings, std::string& error);
		void cancel();

		[[nodiscard]] ConvertProgress getProgress() const;
		[[nodiscard]] bool isRunning() const;

		// Called on the conversion's thread with the output folder when a conversion succeeds. Set it once at startup.
		static void setFinishedHandler(std::function<void(const std::string&)> handler) { finishedHandler_ = std::move(handler); }
	};
}
