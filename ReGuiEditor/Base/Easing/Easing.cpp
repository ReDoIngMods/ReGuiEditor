#include "Easing.hpp" // VCIC-Excluded

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <optional>
#include <string_view>

double base::EasingCurves::bounceOut(double t) {
	constexpr double n1 = 7.5625, d1 = 2.75;
	if (t < 1.0 / d1)
		return n1 * t * t;

	if (t < 2.0 / d1) {
		const double u = t - 1.5 / d1;
		return n1 * u * u + 0.75;
	}

	if (t < 2.5 / d1) {
		const double u = t - 2.25 / d1;
		return n1 * u * u + 0.9375;
	}

	const double u = t - 2.625 / d1;
	return n1 * u * u + 0.984375;
}

std::span<const base::EasingCurves::Curve> base::EasingCurves::getAll() {
	static constexpr auto TABLE = std::to_array<Curve>({
		{ "linear", [](double t) -> double {
			return t;
		} },

		{ "easeInSine", [](double t) -> double {
			return 1.0 - std::cos(t * EasingCurves::PI / 2.0);
		} },

		{ "easeOutSine", [](double t) -> double {
			return std::sin(t * EasingCurves::PI / 2.0);
		} },

		{ "easeInOutSine", [](double t) -> double {
			return -(std::cos(EasingCurves::PI * t) - 1.0) / 2.0;
		} },

		{ "easeInQuad", EasingCurves::easeInPow<2> },
		{ "easeOutQuad", EasingCurves::easeOutPow<2> },
		{ "easeInOutQuad", EasingCurves::easeInOutPow<2> },

		{ "easeInCubic", EasingCurves::easeInPow<3> },
		{ "easeOutCubic", EasingCurves::easeOutPow<3> },
		{ "easeInOutCubic", EasingCurves::easeInOutPow<3> },

		{ "easeInQuart", EasingCurves::easeInPow<4> },
		{ "easeOutQuart", EasingCurves::easeOutPow<4> },
		{ "easeInOutQuart", EasingCurves::easeInOutPow<4> },

		{ "easeInQuint", EasingCurves::easeInPow<5> },
		{ "easeOutQuint", EasingCurves::easeOutPow<5> },
		{ "easeInOutQuint", EasingCurves::easeInOutPow<5> },

		{ "easeInExpo", [](double t) -> double {
			return t == 0.0 ? 0.0 : std::pow(2.0, 10.0 * t - 10.0);
		} },

		{ "easeOutExpo", [](double t) -> double {
			return t == 1.0 ? 1.0 : 1.0 - std::pow(2.0, -10.0 * t);
		} },

		{ "easeInOutExpo", [](double t) -> double {
			if (t == 0.0 || t == 1.0)
				return t;

			return t < 0.5 ? std::pow(2.0, 20.0 * t - 10.0) / 2.0 : (2.0 - std::pow(2.0, -20.0 * t + 10.0)) / 2.0;
		} },

		{ "easeInCirc", [](double t) -> double {
			return 1.0 - std::sqrt(1.0 - t * t);
		} },

		{ "easeOutCirc", [](double t) -> double {
			return std::sqrt(1.0 - (t - 1.0) * (t - 1.0));
		} },

		{ "easeInOutCirc", [](double t) -> double {
			return t < 0.5
				? (1.0 - std::sqrt(1.0 - 4.0 * t * t)) / 2.0
				: (std::sqrt(1.0 - (-2.0 * t + 2.0) * (-2.0 * t + 2.0)) + 1.0) / 2.0;
		} },

		{ "easeInBack", [](double t) -> double {
			return EasingCurves::BACK_C3 * t * t * t - EasingCurves::BACK_C1 * t * t;
		} },

		{ "easeOutBack", [](double t) -> double {
			return 1.0 + EasingCurves::BACK_C3 * std::pow(t - 1.0, 3.0) + EasingCurves::BACK_C1 * std::pow(t - 1.0, 2.0);
		} },

		{ "easeInOutBack", [](double t) -> double {
			if (t < 0.5)
				return (std::pow(2.0 * t, 2.0) * ((EasingCurves::BACK_C2 + 1.0) * 2.0 * t - EasingCurves::BACK_C2)) / 2.0;
			else
				return (std::pow(2.0 * t - 2.0, 2.0) * ((EasingCurves::BACK_C2 + 1.0) * (t * 2.0 - 2.0) + EasingCurves::BACK_C2) + 2.0) / 2.0;
		} },

		{ "easeInElastic", [](double t) -> double {
			if (t == 0.0 || t == 1.0)
				return t;

			return -std::pow(2.0, 10.0 * t - 10.0) * std::sin((t * 10.0 - 10.75) * EasingCurves::ELASTIC_C4);
		} },

		{ "easeOutElastic", [](double t) -> double {
			if (t == 0.0 || t == 1.0)
				return t;

			return std::pow(2.0, -10.0 * t) * std::sin((t * 10.0 - 0.75) * EasingCurves::ELASTIC_C4) + 1.0;
		} },

		{ "easeInOutElastic", [](double t) -> double {
			if (t == 0.0 || t == 1.0)
				return t;

			return t < 0.5
				? -(std::pow(2.0, 20.0 * t - 10.0) * std::sin((20.0 * t - 11.125) * EasingCurves::ELASTIC_C5)) / 2.0
				: (std::pow(2.0, -20.0 * t + 10.0) * std::sin((20.0 * t - 11.125) * EasingCurves::ELASTIC_C5)) / 2.0 + 1.0;
		} },

		{ "easeInBounce", [](double t) -> double {
			return 1.0 - EasingCurves::bounceOut(1.0 - t);
		} },

		{ "easeOutBounce", EasingCurves::bounceOut },

		{ "easeInOutBounce", [](double t) -> double {
			return t < 0.5 ? (1.0 - EasingCurves::bounceOut(1.0 - 2.0 * t)) / 2.0 : (1.0 + EasingCurves::bounceOut(2.0 * t - 1.0)) / 2.0;
		} },
	});

	return TABLE;
}

size_t base::Easing::getCount() {
	return EasingCurves::getAll().size();
}

std::optional<size_t> base::Easing::findByName(std::string_view name) {
	const std::span<const EasingCurves::Curve> curves = EasingCurves::getAll();
	const auto iterator = std::find_if(curves.begin(), curves.end(), [name](const EasingCurves::Curve& curve) -> bool {
		return name == curve.name;
	});

	if (iterator == curves.end())
		return std::nullopt;

	return static_cast<size_t>(std::distance(curves.begin(), iterator));
}

double base::Easing::evaluate(size_t id, double t) {
	return EasingCurves::getAll()[id].function(t);
}

double base::Easing::easeInBack(double t) {
	return EasingCurves::BACK_C3 * t * t * t - EasingCurves::BACK_C1 * t * t;
}

double base::Easing::easeOutBack(double t) {
	return 1.0 + EasingCurves::BACK_C3 * std::pow(t - 1.0, 3.0) + EasingCurves::BACK_C1 * std::pow(t - 1.0, 2.0);
}
