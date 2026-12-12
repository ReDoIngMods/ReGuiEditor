#pragma once

namespace base::Math {
	template <typename T>
	[[nodiscard]] constexpr T lerp(T a, T b, T t) {
		return a + (b - a) * t;
	}
}
