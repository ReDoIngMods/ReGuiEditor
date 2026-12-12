#pragma once
#include <QtGui/QColor>
#include <QtGui/QIcon>

#include <string>
#include <unordered_map>

namespace platform {
	class FileSystem;
}

namespace ui {
	// Rasterizes SVG files from the data directory into icons and keeps them.
	class IconCache {
		platform::FileSystem& fileSystem_;
		std::unordered_map<std::string, QIcon> icons_;
	public:
		explicit IconCache(platform::FileSystem& fileSystem) : fileSystem_(fileSystem) {}

		// `currentColor` in the SVG becomes `tint`. A file that cannot be read or rasterized gives a null icon.
		[[nodiscard]] QIcon icon(const std::string& virtualPath, int logicalSize, const QColor& tint);

		// The largest PNG image inside an .ico file. A file that cannot be read gives a null icon.
		[[nodiscard]] QIcon applicationIcon(const std::string& virtualPath);
	};
}
