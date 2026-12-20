#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace video {
	// Codecs the bank writer can put into the FSB5 that sits at the end of a bank.
	enum class FsbCodec {
		Pcm16,     // FSB5 mode 2, little endian 16 bit PCM
		ImaAdpcm   // FSB5 mode 7, 36 byte blocks of 64 samples per channel (Xbox IMA layout), about 4:1
	};

	struct FsbInput {
		const int16_t* pcm = nullptr;  // interleaved samples
		size_t frames = 0;             // samples per channel
		int channels = 2;              // 1 or 2
		int sampleRate = 32000;        // one of the FSB5 frequency table entries (22050, 24000, 32000, 44100, 48000, ...)
		std::string name;              // name of the sample in the FSB5 name table
		FsbCodec codec = FsbCodec::Pcm16;
	};

	class FsbEncoder final {
	public:
		FsbEncoder() = delete;

		[[nodiscard]] static std::optional<FsbCodec> parseCodec(std::string_view name);
		[[nodiscard]] static const char* codecName(FsbCodec codec);

		// Builds an FSB5 (version 1) holding one sample. Returns false with a message in error on invalid input.
		// The result is a multiple of 32 bytes so it can start on a 32 byte boundary inside the bank file.
		[[nodiscard]] static bool encode(const FsbInput& input, std::vector<uint8_t>& fsb, std::string& error);
	};
}
