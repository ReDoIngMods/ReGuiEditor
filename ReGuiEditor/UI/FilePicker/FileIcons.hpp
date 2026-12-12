#pragma once
#include <QtGui/QIcon>

#include <string>
#include <unordered_map>

namespace platform {
	class FileSystem;
}

namespace ui {
	class IconCache;

	// Icons for directory entries by file type, from Data/Icons/IconTranslation.json.
	class FileIcons {
		static constexpr const char* ICON_TRANSLATION_PATH = "$RGE_DATA/Icons/IconTranslation.json";

		IconCache& icons_;

		std::unordered_map<std::string, std::string> extensionToIcon_;
		std::string folderIcon_;
		std::string defaultFileIcon_;

		[[nodiscard]] static std::string normalizeExtension(std::string extension);

		[[nodiscard]] QIcon load(const std::string& virtualPath, int logicalSize) const;
	public:
		// A configuration that cannot be read is logged; the icons are then empty.
		FileIcons(platform::FileSystem& fileSystem, IconCache& icons);

		[[nodiscard]] QIcon folder(int logicalSize) const;
		[[nodiscard]] QIcon file(const std::string& fileName, int logicalSize) const;
	};
}
