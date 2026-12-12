#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace platform {
	constexpr uint32_t SVG_KEEP_SIZE = static_cast<uint32_t>(-1);

	class SvgRasterizer {
		static constexpr float SVG_DPI = 96.0f;
		static constexpr std::string_view CURRENT_COLOR = "currentColor";

		// NanoSVG has no notion of currentColor, so the keyword is replaced by the requested color before parsing.
		[[nodiscard]] static bool replaceCurrentColor(std::string& text, uint32_t rgba);
	public:
		// Renders the SVG into straight-alpha BGRA pixels. If width and/or height is SVG_KEEP_SIZE it is derived
		// from the document's natural size (keeping the aspect ratio) and written back. The image is fitted
		// inside the final size and centered. `currentColor` in the document is replaced by `rgba` (0xRRGGBBAA).
		[[nodiscard]] static bool renderSVG(const std::vector<uint8_t>& svg, uint32_t& width, uint32_t& height, uint32_t rgba, std::vector<uint8_t>& pixels);
	};
}
