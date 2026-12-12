#pragma once
#include <cstdint>

namespace base::Noise {
	constexpr int MAX_OCTAVES = 32;

	struct PerlinHelpers {
		[[nodiscard]] static float fadeCurve(float t);
		[[nodiscard]] static float perlinGradient(uint32_t hash, float x, float y);
		[[nodiscard]] static float getPerlinCornerValue(int cellX, int cellY, int offsetX, int offsetY, float localX, float localY, int32_t seed);
	};

	[[nodiscard]] float perlin2d(float x, float y, int32_t seed);
	[[nodiscard]] float octavePerlin2d(float x, float y, int octaves, int32_t seed);
}
