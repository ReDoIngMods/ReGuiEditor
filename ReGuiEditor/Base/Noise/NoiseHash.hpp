#pragma once
#include <cstdint>

namespace base::Noise {
	[[nodiscard]] inline constexpr uint32_t finalize(uint32_t hash) {
		hash ^= hash >> 16;
		hash *= 0x85EBCA6Bu;
		hash ^= hash >> 13;
		hash *= 0xC2B2AE35u;
		hash ^= hash >> 16;
		return hash;
	}

	[[nodiscard]] inline constexpr uint32_t hash2d(int32_t x, int32_t y, int32_t seed) {
		const uint32_t hashedSeed = finalize(static_cast<uint32_t>(seed));
		const uint32_t hashedY = finalize(static_cast<uint32_t>(y) * 0x85EBCA77u ^ hashedSeed);

		return finalize(static_cast<uint32_t>(x) * 0x9E3779B1u ^ hashedY);
	}
}
