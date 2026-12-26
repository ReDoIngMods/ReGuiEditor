#pragma once
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	class DataManager;
	class FontManager;

	struct SkinInfo {
		std::string name;
		std::string source;
		bool isTemplate = false;  // A skin of a widget with parts (Button), made of other skins, not a skin of its own.
		std::string texture;      // The picture file the skin is cut from; empty when it has none.
		int width = 0;            // The size the skin is made for, in pixels.
		int height = 0;
		int partCount = 0;        // The pieces it is drawn from.
		int stateCount = 0;
		std::vector<std::string> widgetTypes; // The MyGUI widget types the game's layouts use the skin on; empty when no layout uses it.
	};

	struct FontInfo {
		std::string name;
		std::string source;
		std::string file;         // The font file.
		float size = 0.0f;
		float letterSpacing = 0.0f;
		bool hasAllCharacters = false;
		std::string characters;   // What it can draw, as text, when not all.
	};

	// The skins and fonts a widget can use: the game's and the ones mods add with resource files. A resource file is a MyGUI XML
	// (`<MyGUI type="Resource">`) with skins, fonts (`ResourceTrueTypeFont`) or both.
	class ResourceCatalog {
	public:
		static constexpr const char* GAME_SOURCE = "Scrap Mechanic";
	private:
		static constexpr const char* FONT_RESOURCE_TYPE = "ResourceTrueTypeFont";

		DataManager& dataManager_;
		FontManager& fontManager_;
		platform::FileSystem& fileSystem_;

		struct LoadedFile {
			std::string path;
			std::string folder;
			bool isFontFile = false;
		};
		std::map<std::string, std::vector<LoadedFile>> filesBySource_;
		std::map<std::string, std::string> sourceOfName_; // only the resources a mod added

		std::map<std::string, std::set<std::string>> typesBySkin_; // from the game's layouts
		bool hasScannedLayouts_ = false;

		void scanLayouts();
		void scanFolder(const std::string& folder);
		void claimNewResources(const std::set<std::string>& before, const std::string& source);
	public:
		ResourceCatalog(DataManager& dataManager, FontManager& fontManager, platform::FileSystem& fileSystem) : dataManager_(dataManager), fontManager_(fontManager), fileSystem_(fileSystem) {}

		// Loads a resource file for `source` (the name of the mod). A file of fonts looks for its font files next to itself.
		[[nodiscard]] bool load(const std::string& path, const std::string& source);

		// Takes away everything `source` loaded.
		void unload(const std::string& source);

		[[nodiscard]] std::vector<SkinInfo> getSkins();
		[[nodiscard]] std::vector<FontInfo> getFonts() const;

		// The pieces of a skin (a rectangle each, from the top left of the widget) when the widget has this size: what stretches and what keeps its size. Empty for a template.
		[[nodiscard]] std::vector<std::array<int, 4>> getSkinParts(const std::string& name, int width, int height) const;
	};
}
