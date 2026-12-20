#include "FsbEncoder.hpp"

#include "BankFormat.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace {
	using namespace video::bank;

	// Frequency table of the FSB5 sample header (4 bit index), see BankFormat.hpp.
	std::optional<uint32_t> frequencyIndex(int sampleRate) {
		for (size_t index = 0; index < FSB5_FREQUENCIES.size(); ++index) {
			if (FSB5_FREQUENCIES[index] == sampleRate)
				return static_cast<uint32_t>(index);
		}

		return std::nullopt;
	}

	void put32(std::vector<uint8_t>& out, uint32_t value) {
		for (int shift = 0; shift < 32; shift += 8)
			out.push_back(static_cast<uint8_t>(value >> shift));
	}

	void put64(std::vector<uint8_t>& out, uint64_t value) {
		for (int shift = 0; shift < 64; shift += 8)
			out.push_back(static_cast<uint8_t>(value >> shift));
	}

	void putFloat(std::vector<uint8_t>& out, float value) {
		uint32_t bits = 0;
		std::memcpy(&bits, &value, sizeof(bits));
		put32(out, bits);
	}

	size_t roundUp(size_t value, size_t multiple) {
		return (value + multiple - 1) / multiple * multiple;
	}

	// Standard IMA ADPCM tables (the same the game's fmod.dll decodes with).
	constexpr std::array<int16_t, 89> IMA_STEPS = {
		7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130,
		143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
		1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
		9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
	};
	constexpr std::array<int, 8> IMA_INDEX_ADJUST = { -1, -1, -1, -1, 2, 4, 6, 8 };

	struct ImaChannel {
		int predictor = 0;
		int index = 0;
	};

	// Encodes one nibble and advances the decoder state exactly like the FMOD decoder does.
	uint8_t imaEncodeSample(ImaChannel& state, int sample) {
		const int step = IMA_STEPS[state.index];
		int diff = sample - state.predictor;
		uint8_t nibble = 0;
		if (diff < 0) {
			nibble = 8;
			diff = -diff;
		}

		int tempStep = step;
		int delta = step >> 3;
		if (diff >= tempStep) {
			nibble |= 4;
			diff -= tempStep;
			delta += step;
		}
		tempStep >>= 1;
		if (diff >= tempStep) {
			nibble |= 2;
			diff -= tempStep;
			delta += step >> 1;
		}
		tempStep >>= 1;
		if (diff >= tempStep) {
			nibble |= 1;
			delta += step >> 2;
		}

		state.predictor = std::clamp(state.predictor + ((nibble & 8) != 0 ? -delta : delta), -32768, 32767);
		state.index = std::clamp(state.index + IMA_INDEX_ADJUST[nibble & 7], 0, 88);
		return nibble;
	}

	// One block of one channel: 4 byte header (first sample, step index) and 63 nibbles; the 64th nibble stays 0.
	struct ImaBlock {
		std::array<uint8_t, 4> header{};
		std::array<uint8_t, IMA_BLOCK_DATA_BYTES> nibbles{};
	};

	ImaBlock imaEncodeBlock(ImaChannel& state, const int16_t* pcm, size_t frames, size_t first, int channels, int channel) {
		const auto sampleAt = [&](size_t frame) -> int {
			return frame < frames ? pcm[frame * static_cast<size_t>(channels) + static_cast<size_t>(channel)] : 0;
		};

		ImaBlock block;
		state.predictor = sampleAt(first);
		block.header[0] = static_cast<uint8_t>(state.predictor & 0xFF);
		block.header[1] = static_cast<uint8_t>((state.predictor >> 8) & 0xFF);
		block.header[2] = static_cast<uint8_t>(state.index);
		block.header[3] = 0;
		for (size_t sample = 1; sample < IMA_SAMPLES_PER_BLOCK; ++sample) {
			const uint8_t nibble = imaEncodeSample(state, sampleAt(first + sample));
			const size_t position = sample - 1;
			block.nibbles[position / 2] |= static_cast<uint8_t>(nibble << ((position & 1) * 4));
		}

		return block;
	}

	std::vector<uint8_t> encodeIma(const video::FsbInput& input) {
		const size_t blocks = (input.frames + IMA_SAMPLES_PER_BLOCK - 1) / IMA_SAMPLES_PER_BLOCK;
		std::vector<uint8_t> data;
		data.reserve(blocks * IMA_BLOCK_BYTES * static_cast<size_t>(input.channels));

		std::array<ImaChannel, 2> states;
		for (size_t blockIndex = 0; blockIndex < blocks; ++blockIndex) {
			const size_t first = blockIndex * IMA_SAMPLES_PER_BLOCK;
			if (input.channels == 1) {
				const ImaBlock block = imaEncodeBlock(states[0], input.pcm, input.frames, first, 1, 0);
				data.insert(data.end(), block.header.begin(), block.header.end());
				data.insert(data.end(), block.nibbles.begin(), block.nibbles.end());
				continue;
			}

			// Stereo: both headers first, then the nibble words alternate left, right, left, right (4 bytes each).
			const ImaBlock left = imaEncodeBlock(states[0], input.pcm, input.frames, first, 2, 0);
			const ImaBlock right = imaEncodeBlock(states[1], input.pcm, input.frames, first, 2, 1);
			data.insert(data.end(), left.header.begin(), left.header.end());
			data.insert(data.end(), right.header.begin(), right.header.end());
			for (size_t word = 0; word < IMA_BLOCK_DATA_BYTES / 4; ++word) {
				data.insert(data.end(), left.nibbles.begin() + static_cast<ptrdiff_t>(word * 4), left.nibbles.begin() + static_cast<ptrdiff_t>(word * 4 + 4));
				data.insert(data.end(), right.nibbles.begin() + static_cast<ptrdiff_t>(word * 4), right.nibbles.begin() + static_cast<ptrdiff_t>(word * 4 + 4));
			}
		}

		return data;
	}

	std::vector<uint8_t> encodePcm16(const video::FsbInput& input) {
		const size_t count = input.frames * static_cast<size_t>(input.channels);
		std::vector<uint8_t> data(count * 2);
		for (size_t index = 0; index < count; ++index) {
			const uint16_t value = static_cast<uint16_t>(input.pcm[index]);
			data[index * 2] = static_cast<uint8_t>(value & 0xFF);
			data[index * 2 + 1] = static_cast<uint8_t>(value >> 8);
		}

		// Studio appends 16 frames of silence behind the samples (resampler look-ahead).
		data.resize(data.size() + FSB5_PCM_TAIL_FRAMES * static_cast<size_t>(input.channels) * 2);
		return data;
	}

	// The 16 byte value at FSB5_HASH_OFFSET identifies the sample data for Studio's change detection; FMOD does not read it.
	std::array<uint8_t, 16> sampleDataHash(const std::vector<uint8_t>& data) {
		uint64_t first = 0xCBF29CE484222325ull;
		uint64_t second = 0x84222325CBF29CE4ull;
		for (const uint8_t byte : data) {
			first = (first ^ byte) * 0x100000001B3ull;
			second = (second ^ static_cast<uint64_t>(byte + 1)) * 0x100000001B3ull;
		}

		std::array<uint8_t, 16> hash{};
		for (int index = 0; index < 8; ++index) {
			hash[static_cast<size_t>(index)] = static_cast<uint8_t>(first >> (index * 8));
			hash[static_cast<size_t>(index) + 8] = static_cast<uint8_t>(second >> (index * 8));
		}

		return hash;
	}
}

std::optional<video::FsbCodec> video::FsbEncoder::parseCodec(std::string_view name) {
	if (name == "pcm16")
		return FsbCodec::Pcm16;

	if (name == "ima")
		return FsbCodec::ImaAdpcm;

	return std::nullopt;
}

const char* video::FsbEncoder::codecName(FsbCodec codec) {
	return codec == FsbCodec::ImaAdpcm ? "ima" : "pcm16";
}

bool video::FsbEncoder::encode(const FsbInput& input, std::vector<uint8_t>& fsb, std::string& error) {
	if (input.pcm == nullptr || input.frames == 0) {
		error = "The audio is empty";
		return false;
	}

	if (input.frames > MAX_SAMPLES) {
		error = "The audio is too long for a bank";
		return false;
	}

	if (input.channels != 1 && input.channels != 2) {
		error = "Only mono and stereo audio can be written to a bank";
		return false;
	}

	const std::optional<uint32_t> frequency = frequencyIndex(input.sampleRate);
	if (!frequency) {
		error = "Unsupported bank sample rate " + std::to_string(input.sampleRate);
		return false;
	}

	if (input.name.empty() || input.name.size() > 200) {
		error = "Invalid sample name";
		return false;
	}

	const bool ima = input.codec == FsbCodec::ImaAdpcm;
	std::vector<uint8_t> data = ima ? encodeIma(input) : encodePcm16(input);
	data.resize(roundUp(data.size(), FSB5_ALIGNMENT));

	float peak = 0.0f;
	for (size_t index = 0; index < input.frames * static_cast<size_t>(input.channels); ++index)
		peak = std::max(peak, std::fabs(static_cast<float>(input.pcm[index])) / 32768.0f);

	// Sample header: mode word (bit 0 = extra chunks follow), then the chunk list.
	std::vector<uint8_t> sampleHeader;
	const uint64_t mode = static_cast<uint64_t>(FSB5_SAMPLE_HAS_EXTRA) | (static_cast<uint64_t>(*frequency) << FSB5_SAMPLE_FREQUENCY_SHIFT) |
		(static_cast<uint64_t>(input.channels - 1) << FSB5_SAMPLE_CHANNELS_SHIFT) | (static_cast<uint64_t>(input.frames) << FSB5_SAMPLE_FRAMES_SHIFT);
	put64(sampleHeader, mode);
	put32(sampleHeader, (static_cast<uint32_t>(FSB5_CHUNK_PEAK_VOLUME) << FSB5_CHUNK_TYPE_SHIFT) | (4u << FSB5_CHUNK_SIZE_SHIFT));
	putFloat(sampleHeader, peak);

	// Name table: one offset (relative to the table) followed by the zero terminated name, padded so that the
	// sample data starts on a 32 byte boundary.
	std::vector<uint8_t> names;
	put32(names, 4);
	names.insert(names.end(), input.name.begin(), input.name.end());
	names.push_back(0);
	names.resize(roundUp(FSB5_HEADER_SIZE + sampleHeader.size() + names.size(), FSB5_ALIGNMENT) - FSB5_HEADER_SIZE - sampleHeader.size());

	fsb.clear();
	fsb.reserve(FSB5_HEADER_SIZE + sampleHeader.size() + names.size() + data.size());
	fsb.insert(fsb.end(), FSB5_MAGIC.begin(), FSB5_MAGIC.end());
	put32(fsb, FSB5_VERSION);
	put32(fsb, 1);
	put32(fsb, static_cast<uint32_t>(sampleHeader.size()));
	put32(fsb, static_cast<uint32_t>(names.size()));
	put32(fsb, static_cast<uint32_t>(data.size()));
	put32(fsb, ima ? FSB5_MODE_IMAADPCM : FSB5_MODE_PCM16);
	fsb.resize(FSB5_HASH_OFFSET, 0);
	const std::array<uint8_t, 16> hash = sampleDataHash(data);
	fsb.insert(fsb.end(), hash.begin(), hash.end());
	fsb.resize(FSB5_HEADER_SIZE, 0);
	fsb.insert(fsb.end(), sampleHeader.begin(), sampleHeader.end());
	fsb.insert(fsb.end(), names.begin(), names.end());
	fsb.insert(fsb.end(), data.begin(), data.end());
	return true;
}
