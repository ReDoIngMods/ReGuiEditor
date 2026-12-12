#include "IconCache.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>
#include <Platform/Imaging/SvgRasterizer.hpp>

#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtGui/QPixmap>
#include <QtGui/QScreen>

#include <cstdint>
#include <format>
#include <string>
#include <vector>

QIcon ui::IconCache::icon(const std::string& virtualPath, int logicalSize, const QColor& tint) {
	const qreal devicePixelRatio = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
	const uint32_t rgba = (static_cast<uint32_t>(tint.red()) << 24) | (static_cast<uint32_t>(tint.green()) << 16) | (static_cast<uint32_t>(tint.blue()) << 8) | static_cast<uint32_t>(tint.alpha());

	const std::string key = std::format("{}|{}|{:08x}|{}", virtualPath, logicalSize, rgba, devicePixelRatio);
	const auto cached = this->icons_.find(key);
	if (cached != this->icons_.end())
		return cached->second;

	QIcon icon;

	std::vector<uint8_t> svg;
	if (this->fileSystem_.readFile(virtualPath, svg)) {
		uint32_t pixelSize = static_cast<uint32_t>(logicalSize * devicePixelRatio + 0.5);
		uint32_t pixelWidth = pixelSize;
		uint32_t pixelHeight = pixelSize;

		std::vector<uint8_t> pixels;
		if (platform::SvgRasterizer::renderSVG(svg, pixelWidth, pixelHeight, rgba, pixels)) {
			// The rasterizer gives straight-alpha BGRA, which is what Format_ARGB32 holds on little-endian machines.
			QPixmap pixmap = QPixmap::fromImage(QImage(pixels.data(), static_cast<int>(pixelWidth), static_cast<int>(pixelHeight), static_cast<qsizetype>(pixelWidth) * 4, QImage::Format_ARGB32).copy());
			pixmap.setDevicePixelRatio(devicePixelRatio);

			icon = QIcon(pixmap);
		}
	} else {
		LOG_WARNING(CATEGORY_UI, "Failed to read the icon '{}'.", virtualPath);
	}

	this->icons_.emplace(key, icon);
	return icon;
}

QIcon ui::IconCache::applicationIcon(const std::string& virtualPath) {
	std::vector<uint8_t> bytes;
	if (!this->fileSystem_.readFile(virtualPath, bytes)) {
		LOG_WARNING(CATEGORY_UI, "Failed to read the icon '{}'.", virtualPath);
		return {};
	}

	constexpr size_t HEADER_SIZE = 6;
	constexpr size_t ENTRY_SIZE = 16;

	const auto readU32 = [&](size_t offset) -> size_t {
		return static_cast<size_t>(bytes[offset]) | (static_cast<size_t>(bytes[offset + 1]) << 8) | (static_cast<size_t>(bytes[offset + 2]) << 16) | (static_cast<size_t>(bytes[offset + 3]) << 24);
	};

	QIcon icon;
	if (bytes.size() < HEADER_SIZE)
		return icon;

	const size_t count = static_cast<size_t>(bytes[4]) | (static_cast<size_t>(bytes[5]) << 8);
	for (size_t index = 0; index < count && HEADER_SIZE + (index + 1) * ENTRY_SIZE <= bytes.size(); ++index) {
		const size_t entry = HEADER_SIZE + index * ENTRY_SIZE;
		const size_t size = readU32(entry + 8);
		const size_t offset = readU32(entry + 12);
		if (offset > bytes.size() || size > bytes.size() - offset)
			continue;

		const QImage image = QImage::fromData(bytes.data() + offset, static_cast<int>(size), "PNG");
		if (!image.isNull())
			icon.addPixmap(QPixmap::fromImage(image));
	}

	return icon;
}
