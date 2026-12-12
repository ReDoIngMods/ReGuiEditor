#pragma once

class QApplication;

namespace platform {
	class FileSystem;
}

namespace ui {
	struct ThemeSupport {
		static constexpr int MIN_BODY_FONT_SIZE = 10;
		static constexpr int MAX_BODY_FONT_SIZE = 20;

		static constexpr const char* FONT_PATHS[] = {
			"$RGE_DATA/Fonts/Inter-Regular.ttf",
			"$RGE_DATA/Fonts/Inter-Medium.ttf",
			"$RGE_DATA/Fonts/Inter-SemiBold.ttf"
		};

		static constexpr const char* BODY_FONT_FAMILY = "Inter";

		// The accent colour; style sheets use these as $ACCENT, $ACCENT_FILL and $ACCENT_TEXT.
		static constexpr const char* ACCENT = "#E9A23B";      // Focus borders, bars and spinners.
		static constexpr const char* ACCENT_FILL = "#C27A1C"; // Selected rows, checked controls; white text sits on it.
		static constexpr const char* ACCENT_TEXT = "#F2B864"; // Links.

		// A flat dark look: charcoal panels, near-black title bars, one orange accent.
		static void applyPalette(QApplication& application);
	};

	// Sets the interface font size in pixels, which is also the interface scale (12 px is 100%). Style sheets must be applied again.
	void setBodyFontSize(QApplication& application, int pixelSize);

	// Fusion style, the editor palette and the Inter fonts. Style sheets are loaded by StyleSheets. False if a font cannot be read.
	[[nodiscard]] bool applyTheme(QApplication& application, platform::FileSystem& fileSystem);
}
