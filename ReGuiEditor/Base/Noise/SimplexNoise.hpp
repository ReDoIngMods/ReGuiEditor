#pragma once
#include <array>
#include <cstdint>

namespace base::Noise {
	struct SimplexHelpers {
		static constexpr float SIMPLEX_RADIUS_SQUARED_1D = 1.0f;
		static constexpr float SIMPLEX_RADIUS_SQUARED_2D = 0.5f;
		static constexpr float SIMPLEX_RADIUS_SQUARED_3D = 0.6f;

		static const thread_local std::array<uint8_t, 512> PERMUTATION;

		[[nodiscard]] static std::array<uint8_t, 512> generatePermutationTable();

		[[nodiscard]] static float simplexGradient1d(int hash, float x);
		[[nodiscard]] static float simplexGradient2d(int hash, float x, float y);
		[[nodiscard]] static float simplexGradient3d(int hash, float x, float y, float z);
		[[nodiscard]] static float simplexFalloff(float radiusSquared, float distanceSquared);

		[[nodiscard]] static int getSimplexHash(int x);
		[[nodiscard]] static int getSimplexHash(int x, int y);
		[[nodiscard]] static int getSimplexHash(int x, int y, int z);

		[[nodiscard]] static float getSimplexCornerValue1d(int cell, float x);
		[[nodiscard]] static float getSimplexCornerValue2d(int cellX, int cellY, float x, float y);
		[[nodiscard]] static float getSimplexCornerValue3d(int cellX, int cellY, int cellZ, float x, float y, float z);
	};

	// All three return roughly [-1, 1] and are deterministic per thread (the permutation table is shuffled once per thread).
	[[nodiscard]] float simplex1d(float x);
	[[nodiscard]] float simplex2d(float x, float y);
	[[nodiscard]] float simplex3d(float x, float y, float z);
}
