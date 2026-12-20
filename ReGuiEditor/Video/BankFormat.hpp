#pragma once
#include <array>
#include <cstdint>
#include <cstddef>

// What the bank writer knows about FMOD Studio 2.02.05 banks. A bank is a RIFF file of type "FEV "; the writer
// rewrites two template banks (Data/Fmod/VideoTemplate.bank and .strings.bank, made by Tools/Fmod/make_template.py)
// and changes only the fields below. Everything else (mixer, routing, the event's timeline) is copied from the template.
//
// Each rule was derived by diffing banks that FMOD Studio built from projects that differ in one thing
// (Tools/Fmod/make_reference_banks.py), then confirmed by loading the result with the game's own fmod.dll
// (Tools/Fmod/bankcheck.py): the event is found, its length is right and its sound matches the source.
namespace video::bank {
	// What the template contains.
	inline constexpr const char* TEMPLATE_BANK_NAME = "regui_template";
	inline constexpr const char* TEMPLATE_EVENT_PATH = "event:/regui/template/video";
	inline constexpr int TEMPLATE_SAMPLE_RATE = 32000;

	// The parameters of the template's event (they set its volume and pitch) and of the audio part of the effect that plays it: scripts set them with
	// Effect:setParameter. The volume is a factor from 0 to 2, the pitch is in semitones from -24 to 24.
	inline constexpr const char* PARAMETER_VOLUME = "regui_volume";
	inline constexpr const char* PARAMETER_PITCH = "regui_pitch";
	inline constexpr double PARAMETER_VOLUME_START = 1.0;
	inline constexpr double PARAMETER_PITCH_START = 0.0;

	// The name of the one sample inside the FSB5.
	inline constexpr const char* SAMPLE_NAME = "video";

	// Set to false to make the converter export only audio.wav.
	inline constexpr bool BANK_WRITER_ENABLED = true;

	// The GUID of a bank in its strings bank is the bank's GUID xor this (the strings bank is a separate bank with a GUID of its own).
	inline constexpr std::array<uint8_t, 16> STRINGS_BANK_XOR = { 0xd4, 0x20, 0x1d, 0x98, 0x7b, 0x71, 0x42, 0x4c, 0x86, 0x49, 0x8a, 0xfe, 0xf1, 0xf3, 0x06, 0x98 };

	// Chunk paths (list types in the RIFF tree, "/" for nesting, [n] for the n-th chunk of that name).
	//   PROJ/BNKI            first 16 bytes: the bank's GUID.
	//   PROJ/EVTS/EVNT/EVTB  first 16 bytes: the event's GUID. EVNT lists follow the LCNT chunk, sorted by that GUID (bytewise).
	//   PROJ/HASH            u16 (count << 1), u16, then count entries of 20 bytes (the event GUID and 4 bytes of hash); sorted by GUID.
	//   PROJ/TLNS/TMLN[0]/TLNB  bytes 0x2a..0x2d: the length of the event's timeline in 1/48000 s, little endian.
	//   PROJ/SNDH            u16 3, u16 8, u32 offset of the FSB5 in the file, u32 size of the FSB5.
	//   SND                  zero padding so the FSB5 starts on a 32 byte boundary, then the FSB5 (last chunk of the file).
	// In the strings bank:
	//   PROJ/BNKI            first 16 bytes: the bank's GUID xor STRINGS_BANK_XOR.
	//   PROJ/STDT            a trie of every path (bank:/, bus:/, event:/ ...) with the GUID it names; rebuilt whole.
	inline constexpr int TIMELINE_LENGTH_OFFSET = 0x2a;
	inline constexpr int TIMELINE_UNITS_PER_SECOND = 48000;
	inline constexpr int HASH_ENTRY_SIZE = 20;
	inline constexpr int SOUND_ALIGNMENT = 32;

	// The FSB5 container at the end of a bank (one sample). Sample header: a 64 bit word with
	// bit 0 = chunks follow, bits 1-4 = frequency index, bit 5 = channels - 1, bits 6-33 = data offset / 32 (0: one sample), bits 34-63 = frames;
	// then chunks (u32: bit 0 more chunks, bits 1-24 size, bits 25-31 type). The one chunk is the peak volume (type 13, a float).
	inline constexpr std::array<char, 4> FSB5_MAGIC = { 'F', 'S', 'B', '5' };
	inline constexpr uint32_t FSB5_VERSION = 1;
	inline constexpr size_t FSB5_HEADER_SIZE = 60;
	inline constexpr size_t FSB5_HASH_OFFSET = 36; // 16 bytes after the 8 zero bytes that follow the mode word; FMOD does not read it.
	inline constexpr size_t FSB5_ALIGNMENT = 32;
	inline constexpr uint32_t FSB5_MODE_PCM16 = 2;
	inline constexpr uint32_t FSB5_MODE_IMAADPCM = 7;
	inline constexpr uint32_t FSB5_SAMPLE_HAS_EXTRA = 1;
	inline constexpr uint32_t FSB5_SAMPLE_FREQUENCY_SHIFT = 1;
	inline constexpr uint32_t FSB5_SAMPLE_CHANNELS_SHIFT = 5;
	inline constexpr uint32_t FSB5_SAMPLE_FRAMES_SHIFT = 34;
	inline constexpr uint32_t FSB5_CHUNK_SIZE_SHIFT = 1;
	inline constexpr uint32_t FSB5_CHUNK_TYPE_SHIFT = 25;
	inline constexpr uint32_t FSB5_CHUNK_PEAK_VOLUME = 13;
	inline constexpr size_t FSB5_PCM_TAIL_FRAMES = 16; // Studio appends this much silence behind PCM samples.
	inline constexpr size_t MAX_SAMPLES = (1ull << 30) - 1;
	inline constexpr std::array<int, 10> FSB5_FREQUENCIES = { 4000, 8000, 11000, 11025, 16000, 22050, 24000, 32000, 44100, 48000 };

	// IMA ADPCM blocks: 64 samples per channel in 36 bytes (a 4 byte header and 63 nibbles).
	inline constexpr size_t IMA_SAMPLES_PER_BLOCK = 64;
	inline constexpr size_t IMA_BLOCK_BYTES = 36;
	inline constexpr size_t IMA_BLOCK_DATA_BYTES = 32;
}
