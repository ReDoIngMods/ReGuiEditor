#pragma once
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace base {
	template <typename T>
	void hashCombine(size_t& seed, const T& value) {
		seed ^= std::hash<T>{}(value) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
	}

	[[nodiscard]] constexpr uint64_t deterministicHashString(std::string_view text) { // Input will always output same hash.
		uint64_t hash = 14695981039346656037ull;
		for (const char character : text) {
			hash ^= static_cast<unsigned char>(character);
			hash *= 1099511628211ull;
		}

		return hash;
	}
}
