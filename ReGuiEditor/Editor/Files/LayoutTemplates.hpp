#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace editor {
	// A layout to start from: a `.regui` file with the name and the description in its metadata.
	struct LayoutTemplate {
		std::string name;
		std::string description;
		std::string source; // "Built-in", or the name of the addon
		std::filesystem::path path;
	};

	// Where the starter layouts are: the editor's own in `Data/Templates`, and the ones an addon brings in `ReGui/Templates` of its mod. An addon adds one by
	// putting a `.regui` file there, with `"metadata": { "name": "...", "description": "..." }`.
	class LayoutTemplates final {
		static constexpr const char* BUILT_IN_DIRECTORY = "$RGE_DATA/Templates";
		static constexpr const char* ADDON_DIRECTORY = "/ReGui/Templates";
		static constexpr const char* EXTENSION = ".regui";
	public:
		struct AddonSource {
			std::string name;
			std::string contentPath; // $CONTENT_<mod id>
		};

		LayoutTemplates() = delete;

		// The built-in templates, then those of each addon in the order given. A file that cannot be read as a layout is left out.
		[[nodiscard]] static std::vector<LayoutTemplate> collect(platform::FileSystem& fileSystem, const std::vector<AddonSource>& addons);
	private:
		static void collectFrom(platform::FileSystem& fileSystem, const std::string& directory, const std::string& source, std::vector<LayoutTemplate>& output);
	};
}
