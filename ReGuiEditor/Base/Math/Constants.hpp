#pragma once

namespace base::Math {
	template <typename T>
	inline constexpr T PI = static_cast<T>(3.14159265358979323846L);

	template <typename T>
	inline constexpr T HALF_PI = PI<T> / static_cast<T>(2);

	template <typename T>
	inline constexpr T DEGREES_TO_RADIANS = PI<T> / static_cast<T>(180);
}
