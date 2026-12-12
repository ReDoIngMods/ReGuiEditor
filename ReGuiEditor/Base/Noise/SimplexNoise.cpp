#include "SimplexNoise.hpp" // VCIC-Excluded

#include <Base/Noise/Random.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

std::array<uint8_t, 512> base::Noise::SimplexHelpers::generatePermutationTable() {
	std::array<uint8_t, 256> shuffled{};
	for (size_t index = 0; index < shuffled.size(); ++index)
		shuffled[index] = static_cast<uint8_t>(index);

	std::shuffle(shuffled.begin(), shuffled.end(), getRandomGenerator());

	std::array<uint8_t, 512> table{};
	for (size_t index = 0; index < table.size(); ++index)
		table[index] = shuffled[index & 255];

	return table;
}

thread_local const std::array<uint8_t, 512> base::Noise::SimplexHelpers::PERMUTATION = base::Noise::SimplexHelpers::generatePermutationTable();

float base::Noise::SimplexHelpers::simplexGradient1d(int hash, float x) {
	const float magnitude = 1.0f + static_cast<float>(hash & 7);
	return ((hash & 8) ? -magnitude : magnitude) * x;
}

float base::Noise::SimplexHelpers::simplexGradient2d(int hash, float x, float y) {
	hash &= 7;

	const float major = hash < 4 ? x : y;
	const float minor = hash < 4 ? y : x;

	return ((hash & 1) ? -major : major) + ((hash & 2) ? -2.0f * minor : 2.0f * minor);
}

float base::Noise::SimplexHelpers::simplexGradient3d(int hash, float x, float y, float z) {
	hash &= 15;

	const float a = hash < 8 ? x : y;
	const float b = hash < 4 ? y : (hash == 12 || hash == 14 ? x : z);

	return ((hash & 1) ? -a : a) + ((hash & 2) ? -b : b);
}

float base::Noise::SimplexHelpers::simplexFalloff(float radiusSquared, float distanceSquared) {
	const float t = radiusSquared - distanceSquared;
	if (t < 0.0f)
		return 0.0f;

	return t * t * t * t;
}

int base::Noise::SimplexHelpers::getSimplexHash(int x) {
	return PERMUTATION[x & 255];
}

int base::Noise::SimplexHelpers::getSimplexHash(int x, int y) {
	return PERMUTATION[(x + PERMUTATION[y & 255]) & 255];
}

int base::Noise::SimplexHelpers::getSimplexHash(int x, int y, int z) {
	return PERMUTATION[(x + PERMUTATION[(y + PERMUTATION[z & 255]) & 255]) & 255];
}

float base::Noise::SimplexHelpers::getSimplexCornerValue1d(int cell, float x) {
	return simplexFalloff(SIMPLEX_RADIUS_SQUARED_1D, x * x) * simplexGradient1d(getSimplexHash(cell), x);
}

float base::Noise::SimplexHelpers::getSimplexCornerValue2d(int cellX, int cellY, float x, float y) {
	return simplexFalloff(SIMPLEX_RADIUS_SQUARED_2D, x * x + y * y) * simplexGradient2d(getSimplexHash(cellX, cellY), x, y);
}

float base::Noise::SimplexHelpers::getSimplexCornerValue3d(int cellX, int cellY, int cellZ, float x, float y, float z) {
	return simplexFalloff(SIMPLEX_RADIUS_SQUARED_3D, x * x + y * y + z * z) * simplexGradient3d(getSimplexHash(cellX, cellY, cellZ), x, y, z);
}

float base::Noise::simplex1d(float x) {
	const int cell = static_cast<int>(std::floor(x));
	const float local = x - static_cast<float>(cell);

	return 0.395f * (SimplexHelpers::getSimplexCornerValue1d(cell, local) + SimplexHelpers::getSimplexCornerValue1d(cell + 1, local - 1.0f));
}

float base::Noise::simplex2d(float x, float y) {
	constexpr float SKEW = 0.3660254037844386f;   // (sqrt(3) - 1) / 2
	constexpr float UNSKEW = 0.21132486540518713f; // (3 - sqrt(3)) / 6
	constexpr float SCALE = 45.23065f;

	const float skew = (x + y) * SKEW;
	const int cellX = static_cast<int>(std::floor(x + skew));
	const int cellY = static_cast<int>(std::floor(y + skew));
	const float unskew = static_cast<float>(cellX + cellY) * UNSKEW;
	const float localX = x - (static_cast<float>(cellX) - unskew);
	const float localY = y - (static_cast<float>(cellY) - unskew);

	const int stepX = localX > localY ? 1 : 0;
	const int stepY = 1 - stepX;

	const float first = SimplexHelpers::getSimplexCornerValue2d(cellX, cellY, localX, localY);
	const float second = SimplexHelpers::getSimplexCornerValue2d(cellX + stepX, cellY + stepY, localX - static_cast<float>(stepX) + UNSKEW, localY - static_cast<float>(stepY) + UNSKEW);
	const float third = SimplexHelpers::getSimplexCornerValue2d(cellX + 1, cellY + 1, localX - 1.0f + 2.0f * UNSKEW, localY - 1.0f + 2.0f * UNSKEW);

	return SCALE * (first + second + third);
}

float base::Noise::simplex3d(float x, float y, float z) {
	constexpr float SKEW = 1.0f / 3.0f;
	constexpr float UNSKEW = 1.0f / 6.0f;
	constexpr float SCALE = 32.0f;

	const float skew = (x + y + z) * SKEW;
	const int cellX = static_cast<int>(std::floor(x + skew));
	const int cellY = static_cast<int>(std::floor(y + skew));
	const int cellZ = static_cast<int>(std::floor(z + skew));

	const float unskew = static_cast<float>(cellX + cellY + cellZ) * UNSKEW;
	const float localX = x - (static_cast<float>(cellX) - unskew);
	const float localY = y - (static_cast<float>(cellY) - unskew);
	const float localZ = z - (static_cast<float>(cellZ) - unskew);

	struct Step {
		int x;
		int y;
		int z;
	};
	Step first, second;

	if (localX >= localY) {
		if (localY >= localZ) {
			first =  { 1, 0, 0 };
			second = { 1, 1, 0 };
		} else if (localX >= localZ) {
			first =  { 1, 0, 0 };
			second = { 1, 0, 1 };
		} else {
			first =  { 0, 0, 1 };
			second = { 1, 0, 1 };
		}
	} else {
		if (localY < localZ) {
			first =  { 0, 0, 1 };
			second = { 0, 1, 1 };
		} else if (localX < localZ) {
			first =  { 0, 1, 0 };
			second = { 0, 1, 1 };
		} else {
			first =  { 0, 1, 0 };
			second = { 1, 1, 0 };
		}
	}

	const float corner0 = SimplexHelpers::getSimplexCornerValue3d(cellX, cellY, cellZ, localX, localY, localZ);
	const float corner1 = SimplexHelpers::getSimplexCornerValue3d(cellX + first.x, cellY + first.y, cellZ + first.z, localX - static_cast<float>(first.x) + UNSKEW, localY - static_cast<float>(first.y) + UNSKEW, localZ - static_cast<float>(first.z) + UNSKEW);
	const float corner2 = SimplexHelpers::getSimplexCornerValue3d(cellX + second.x, cellY + second.y, cellZ + second.z, localX - static_cast<float>(second.x) + 2.0f * UNSKEW, localY - static_cast<float>(second.y) + 2.0f * UNSKEW, localZ - static_cast<float>(second.z) + 2.0f * UNSKEW);
	const float corner3 = SimplexHelpers::getSimplexCornerValue3d(cellX + 1, cellY + 1, cellZ + 1, localX - 1.0f + 3.0f * UNSKEW, localY - 1.0f + 3.0f * UNSKEW, localZ - 1.0f + 3.0f * UNSKEW);

	return SCALE * (corner0 + corner1 + corner2 + corner3);
}
