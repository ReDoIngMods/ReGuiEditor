#pragma once
#include "VideoTypes.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace video {
	struct AudioData {
		std::vector<int16_t> pcm; // Interleaved.
		int sampleRate = 0;
		int channels = 0;
		double duration = 0.0;
	};

	enum class AudioResultKind { Ok, NoAudio, Failed };

	// Decodes the first audio stream of a video to 16 bit PCM at a rate the bank format has (at most the source's and `audioSampleRate`),
	// mono or stereo, cut to [startSeconds, endSeconds] (0 = to the end).
	[[nodiscard]] AudioResultKind extractAudio(const std::string& utf8Path, const ConvertSettings& settings, AudioData& output, std::string& error);

	// A 16 bit PCM wav file.
	[[nodiscard]] std::vector<uint8_t> makeWav(const AudioData& audio);
}
