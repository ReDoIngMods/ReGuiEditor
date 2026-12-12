#pragma once

class QWidget;

namespace ui {
	// The interface scales with the interface font size: 12 px is 100%. Sizes in code are written for that size
	// (the 4 px grid of Spacing.hpp) and pass through px(); the style sheets are scaled the same way when they load.
	constexpr int BASE_FONT_SIZE = 12;

	void setScale(double scale);
	[[nodiscard]] double getScale();

	// A size written for 100% at the current scale. Hairlines (1-2 px: borders, dividers) stay as they are.
	[[nodiscard]] int px(int base);

	// Fixed sizes that follow the scale: the base size is kept on the widget, and rescaleFixedSizes() applies it again.
	void fixWidth(QWidget* widget, int base);
	void fixHeight(QWidget* widget, int base);
	void fixSize(QWidget* widget, int baseWidth, int baseHeight);
	void rescaleFixedSizes();

	// Private state of the functions above.
	class ScaleState {
		static constexpr int HAIRLINE_LIMIT = 2;
		static constexpr const char* WIDTH_PROPERTY = "rgeFixedWidth";
		static constexpr const char* HEIGHT_PROPERTY = "rgeFixedHeight";

		static inline double scale = 1.0;

		friend void setScale(double scale);
		friend double getScale();
		friend int px(int base);
		friend void fixWidth(QWidget* widget, int base);
		friend void fixHeight(QWidget* widget, int base);
		friend void rescaleFixedSizes();
	};
}
