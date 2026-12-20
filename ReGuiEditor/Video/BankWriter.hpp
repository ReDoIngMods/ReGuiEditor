#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace video {
	using BankGuid = std::array<uint8_t, 16>;

	struct BankSpec {
		std::string bankName;                  // sanitized and limited to 40 characters by the writer
		std::string eventName;                 // the event is event:/regui/<bankName>/<eventName>
		BankGuid bankGuid{};                   // all zero: a fresh random GUID per call
		BankGuid eventGuid{};                  // all zero: a fresh random GUID per call
		std::vector<int16_t> pcm;              // interleaved samples
		int sampleRate = 32000;
		int channels = 2;                      // 1 or 2
		std::string codec = "pcm16";           // "pcm16" or "ima"
		std::vector<uint8_t> templateBank;     // the bytes of Data/Fmod/VideoTemplate.bank
		std::vector<uint8_t> templateStrings;  // the bytes of Data/Fmod/VideoTemplate.strings.bank
	};

	struct BankResult {
		std::string eventPath;                 // the path the effect set has to use
		std::string bankName;                  // the sanitized name that ended up in the files
		std::string eventName;
		BankGuid bankGuid{};
		BankGuid eventGuid{};
	};

	class BankWriter final {
	public:
		BankWriter() = delete;

		// Rewrites the template banks for one soundtrack. Failures return false with a message in error and leave the outputs untouched.
		[[nodiscard]] static bool write(const BankSpec& spec, std::vector<uint8_t>& bank, std::vector<uint8_t>& strings, std::string& error, BankResult* result = nullptr);

		// Lower case letters, digits and underscores; every other run of characters becomes one underscore, leading and
		// trailing underscores are dropped.
		[[nodiscard]] static std::string sanitizeName(std::string_view name);

		[[nodiscard]] static BankGuid randomGuid();
		[[nodiscard]] static std::string guidToString(const BankGuid& guid);
	};
}
