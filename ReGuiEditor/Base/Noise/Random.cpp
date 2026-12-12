#include "Random.hpp" // VCIC-Excluded

#include <random>

thread_local std::random_device base::Noise::RandomState::device;
thread_local std::mt19937 base::Noise::RandomState::generator(base::Noise::RandomState::device());

std::mt19937& base::Noise::getRandomGenerator() {
	return RandomState::generator;
}

float base::Noise::randomUnitFloat() {
	return std::uniform_real_distribution<float>(0.0f, 1.0f)(RandomState::generator);
}

float base::Noise::randomNormal(float mean, float deviation) {
	return std::normal_distribution<float>(mean, deviation)(RandomState::generator);
}
