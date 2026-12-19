#pragma once
#include <filesystem>
#include <string>

namespace editor {
	// The small pictures that show what a layout looks like. A layout of the user's has its picture in the cache, made when the layout is opened or saved;
	// a template has one next to its file: `Name.regui` and `Name.jpg`.
	class LayoutPreviews final {
		static constexpr const char* CACHE_DIRECTORY = "$RGE_CACHE_DATA/Previews";
	public:
		// The width of the pictures that are made; they are drawn much smaller, and the rest keeps them sharp on a screen of a high density.
		static constexpr int WIDTH = 480;

		LayoutPreviews() = delete;

		// Where the picture of a layout file is kept. The place depends on the path only, so a moved file has no picture until it is opened again.
		[[nodiscard]] static std::string getCachePath(const std::filesystem::path& layout);

		// Where the picture of a template is: the template's file with `.jpg` instead of `.regui`.
		[[nodiscard]] static std::string getSidecarPath(const std::filesystem::path& templateFile);
	};
}
