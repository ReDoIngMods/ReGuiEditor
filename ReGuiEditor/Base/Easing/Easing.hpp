#pragma once
#include <Base/Math/Constants.hpp>

#include <cmath>
#include <optional>
#include <span>
#include <string_view>

namespace base {
	struct EasingCurves {
		struct Curve {
			const char* name;
			double (*function)(double);
		};

		static constexpr double PI = Math::PI<double>;
		static constexpr double BACK_C1 = 1.70158;
		static constexpr double BACK_C2 = BACK_C1 * 1.525;
		static constexpr double BACK_C3 = BACK_C1 + 1.0;
		static constexpr double ELASTIC_C4 = (2.0 * PI) / 3.0;
		static constexpr double ELASTIC_C5 = (2.0 * PI) / 4.5;

		template <int N> static double easeInPow(double t) { return std::pow(t, N); }
		template <int N> static double easeOutPow(double t) { return 1.0 - std::pow(1.0 - t, N); }
		template <int N> static double easeInOutPow(double t) {
			return t < 0.5 ? std::pow(2.0, N - 1) * std::pow(t, N) : 1.0 - std::pow(-2.0 * t + 2.0, N) / 2.0;
		}

		[[nodiscard]] static double bounceOut(double t);

		[[nodiscard]] static std::span<const Curve> getAll();
	};
}

namespace base::Easing {
	[[nodiscard]] size_t getCount();
	[[nodiscard]] std::optional<size_t> findByName(std::string_view name);

	[[nodiscard]] double evaluate(size_t id, double t);

	[[nodiscard]] double easeInBack(double t);
	[[nodiscard]] double easeOutBack(double t);
}
