#include "LayoutPreviews.hpp"

#include <cctype>
#include <cstdint>
#include <format>

std::string editor::LayoutPreviews::getCachePath(const std::filesystem::path& layout) {
	// FNV-1a over the path in lower case, so that the same file by two spellings of its case has one picture.
	uint64_t hash = 14695981039346656037ull;
	for (const unsigned char character : layout.generic_string()) {
		hash ^= static_cast<uint64_t>(std::tolower(character));
		hash *= 1099511628211ull;
	}

	return std::format("{}/{:016x}.jpg", CACHE_DIRECTORY, hash);
}

std::string editor::LayoutPreviews::getSidecarPath(const std::filesystem::path& templateFile) {
	std::filesystem::path sidecar = templateFile;
	return sidecar.replace_extension(".jpg").generic_string();
}
