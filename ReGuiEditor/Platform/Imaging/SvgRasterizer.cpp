#include "SvgRasterizer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#pragma warning(push, 0)
#define NANOSVG_IMPLEMENTATION
#include <NanoSVG/nanosvg.h>
#define NANOSVGRAST_IMPLEMENTATION
#include <NanoSVG/nanosvgrast.h>
#pragma warning(pop)

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

bool platform::SvgRasterizer::replaceCurrentColor(std::string& text, uint32_t rgba) {
	const std::string hex = std::format("#{:02X}{:02X}{:02X}", (rgba >> 24) & 0xFF, (rgba >> 16) & 0xFF, (rgba >> 8) & 0xFF);

	bool replaced = false;
	for (size_t position = text.find(CURRENT_COLOR); position != std::string::npos; position = text.find(CURRENT_COLOR, position + hex.size())) {
		text.replace(position, CURRENT_COLOR.size(), hex);
		replaced = true;
	}

	return replaced;
}

bool platform::SvgRasterizer::renderSVG(const std::vector<uint8_t>& svg, uint32_t& width, uint32_t& height, uint32_t rgba, std::vector<uint8_t>& pixels) {
	std::string text(reinterpret_cast<const char*>(svg.data()), svg.size());
	const bool usesCurrentColor = replaceCurrentColor(text, rgba);

	std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> image(nsvgParse(text.data(), "px", SVG_DPI), &nsvgDelete);
	if (!image || image->width <= 0.0f || image->height <= 0.0f) {
		LOG_ERROR(CATEGORY_GENERAL, "Failed to parse the SVG document or it has no size.");
		return false;
	}

	const bool hasWidth = width != SVG_KEEP_SIZE;
	const bool hasHeight = height != SVG_KEEP_SIZE;

	if (hasWidth && !hasHeight)
		height = std::max(1u, static_cast<uint32_t>(std::lround(width * image->height / image->width)));
	else if (hasHeight && !hasWidth)
		width = std::max(1u, static_cast<uint32_t>(std::lround(height * image->width / image->height)));
	else if (!hasWidth && !hasHeight) {
		width = std::max(1u, static_cast<uint32_t>(std::lround(image->width)));
		height = std::max(1u, static_cast<uint32_t>(std::lround(image->height)));
	}

	if (width == 0 || height == 0) {
		LOG_ERROR(CATEGORY_GENERAL, "Invalid SVG render size {}x{}.", width, height);
		return false;
	}

	const float scale = std::min(static_cast<float>(width) / image->width, static_cast<float>(height) / image->height);
	const float offsetX = (static_cast<float>(width) - image->width * scale) * 0.5f;
	const float offsetY = (static_cast<float>(height) - image->height * scale) * 0.5f;

	std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rasterizer(nsvgCreateRasterizer(), &nsvgDeleteRasterizer);
	if (!rasterizer) {
		LOG_ERROR(CATEGORY_GENERAL, "Failed to create the SVG rasterizer.");
		return false;
	}

	pixels.assign(static_cast<size_t>(width) * height * 4, 0);
	nsvgRasterize(rasterizer.get(), image.get(), offsetX, offsetY, scale, pixels.data(), static_cast<int>(width), static_cast<int>(height), static_cast<int>(width) * 4);

	const uint32_t colorAlpha = rgba & 0xFF;
	for (size_t index = 0; index < pixels.size(); index += 4) {
		std::swap(pixels[index], pixels[index + 2]);

		if (usesCurrentColor && colorAlpha != 255)
			pixels[index + 3] = static_cast<uint8_t>(pixels[index + 3] * colorAlpha / 255);
	}

	return true;
}
