#include "PerlinNoise.hpp" // VCIC-Excluded

#include <Base/Math/Interpolation.hpp>

#include <Base/Noise/NoiseHash.hpp>

#include <cmath>
#include <cstdint>

float base::Noise::PerlinHelpers::fadeCurve(float t) {
	return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

float base::Noise::PerlinHelpers::perlinGradient(uint32_t hash, float x, float y) {
	switch (hash & 3) {
	case 0:  return  x + y;
	case 1:  return -x + y;
	case 2:  return  x - y;
	default: return -x - y;
	}
}

float base::Noise::PerlinHelpers::getPerlinCornerValue(int cellX, int cellY, int offsetX, int offsetY, float localX, float localY, int32_t seed) {
	const uint32_t hash = hash2d(cellX + offsetX, cellY + offsetY, seed);
	return perlinGradient(hash, localX - static_cast<float>(offsetX), localY - static_cast<float>(offsetY));
}

float base::Noise::perlin2d(float x, float y, int32_t seed) {
	const int cellX = static_cast<int>(std::floor(x));
	const int cellY = static_cast<int>(std::floor(y));

	const float localX = x - static_cast<float>(cellX);
	const float localY = y - static_cast<float>(cellY);

	const float blendX = PerlinHelpers::fadeCurve(localX);
	const float blendY = PerlinHelpers::fadeCurve(localY);

	const float bottom = Math::lerp(PerlinHelpers::getPerlinCornerValue(cellX, cellY, 0, 0, localX, localY, seed), PerlinHelpers::getPerlinCornerValue(cellX, cellY, 1, 0, localX, localY, seed), blendX);
	const float top = Math::lerp(PerlinHelpers::getPerlinCornerValue(cellX, cellY, 0, 1, localX, localY, seed), PerlinHelpers::getPerlinCornerValue(cellX, cellY, 1, 1, localX, localY, seed), blendX);

	return Math::lerp(bottom, top, blendY);
}

float base::Noise::octavePerlin2d(float x, float y, int octaves, int32_t seed) {
	float sum = 0.0f;
	float amplitudeSum = 0.0f;
	float amplitude = 1.0f;
	float frequency = 1.0f;

	for (int octave = 0; octave < octaves; ++octave) {
		sum += perlin2d(x * frequency, y * frequency, seed + octave) * amplitude;
		amplitudeSum += amplitude;
		amplitude *= 0.5f;
		frequency *= 2.0f;
	}

	return sum / amplitudeSum;
}
