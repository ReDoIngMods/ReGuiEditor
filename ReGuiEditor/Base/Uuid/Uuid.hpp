#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace base {
	struct Uuid {
		std::array<uint8_t, 16> bytes{};

		[[nodiscard]] bool operator==(const Uuid& other) const = default;

		[[nodiscard]] bool isNil() const {
			for (const uint8_t byte : this->bytes) {
				if (byte != 0)
					return false;
			}

			return true;
		}

		[[nodiscard]] std::string toString() const {
			char buffer[37];
			std::snprintf(buffer, sizeof(buffer), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
				this->bytes[0], this->bytes[1], this->bytes[2], this->bytes[3], this->bytes[4], this->bytes[5], this->bytes[6], this->bytes[7],
				this->bytes[8], this->bytes[9], this->bytes[10], this->bytes[11], this->bytes[12], this->bytes[13], this->bytes[14], this->bytes[15]);

			return buffer;
		}

		[[nodiscard]] static Uuid generateRandom();
		[[nodiscard]] static Uuid generateNamed(const Uuid& uuidNamespace, std::string_view name);

		[[nodiscard]] static std::optional<Uuid> fromString(std::string_view text) {
			if (text.size() == 38 && text.front() == '{' && text.back() == '}')
				text = text.substr(1, 36);

			if (text.size() != 36)
				return std::nullopt;

			Uuid result;
			size_t byteIndex = 0;
			for (size_t index = 0; index < text.size();) {
				if (index == 8 || index == 13 || index == 18 || index == 23) {
					if (text[index] != '-')
						return std::nullopt;

					++index;
					continue;
				}

				const int high = hexValue(text[index]);
				const int low = hexValue(text[index + 1]);
				if (high < 0 || low < 0)
					return std::nullopt;

				result.bytes[byteIndex++] = static_cast<uint8_t>(high << 4 | low);
				index += 2;
			}

			return result;
		}
	private:
		[[nodiscard]] static bool sha1(const std::string& message, std::array<uint8_t, 20>& digest);

		static int hexValue(char character) {
			if (character >= '0' && character <= '9') return character - '0';
			if (character >= 'a' && character <= 'f') return character - 'a' + 10;
			if (character >= 'A' && character <= 'F') return character - 'A' + 10;
			return -1;
		}
	};
}
