#pragma once
#include <random>

namespace base::Noise {
	struct RandomState {
		static thread_local std::random_device device;
		static thread_local std::mt19937 generator;
	};

	[[nodiscard]] std::mt19937& getRandomGenerator(); // Thread-safe

	// Uniform in [0, 1).
	[[nodiscard]] float randomUnitFloat();
	[[nodiscard]] float randomNormal(float mean, float deviation);
}
