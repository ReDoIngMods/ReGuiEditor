#pragma once
#include "Converter.hpp"
#include "VideoTypes.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace video {
	struct AudioStageOutput {
		bool hasAudio = false; // audio.wav was written
		AudioResult result;
		AudioInfo info; // For video.json
		std::vector<std::string> warnings;
	};

	// The folder of the game install ($GAME_DATA is its Data folder).
	[[nodiscard]] std::optional<std::filesystem::path> findGameDirectory(platform::FileSystem& fileSystem);

	// The soundtrack of a conversion: audio.wav next to the pictures and, unless turned off, an FMOD bank and the effect that plays it.
	// Failures are warnings: the pictures are still good without sound.
	[[nodiscard]] AudioStageOutput runAudioStage(platform::FileSystem& fileSystem, const ConvertSettings& settings);
}
