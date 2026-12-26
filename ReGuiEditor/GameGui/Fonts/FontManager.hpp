#pragma once

#include "FontCharset.hpp"

#include <Base/Cache/ICache.hpp>
#include <Base/Status/StatusSink.hpp>

#include <freetype/freetype.h>

#include <MyGui/MyGUI_IObject.h>
#include <MyGui/MyGUI_IResource.h>
#include <MyGui/MyGUI_Widget.h>

#include <string>
#include <utility>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	class ResolutionManager;
	class MyGuiRenderManager;

	class FontManager {
		static constexpr const char* FACTORY_CATEGORY = "Resource";
		static constexpr const char* FACTORY_TYPE = "ResourceTrueTypeFont";

		static constexpr const char* FONT_CHARSET_RULES_PATH = "$GAME_DATA/Gui/Fonts/ManualFontDataInput.xml";

		static constexpr float REFERENCE_RESOLUTION_WIDTH = 1280.0f;
		static constexpr float SCALE_EXPONENT = 1.0f;

		MyGuiRenderManager& renderManager_;
		ResolutionManager& resolutionManager_;
		platform::FileSystem& fileSystem_;
		base::ICache& cache_;
		base::StatusSink status_;

		FT_Library ftLibrary_ = nullptr;
		std::string lastFontXmlPath_;
		// More font files, which mods add. They load after the game's and again whenever the fonts reload.
		std::vector<std::string> extraFontXmls_;
		FontCharsetRules charsetRules_;

		// Everything the font XML defined, so that loading it again does not hit MyGUI's duplicate-name check.
		std::vector<MyGUI::IResourcePtr> loadedResources_;

		void createFreeTypeFont(MyGUI::IObject*& object);

		void clearFonts();
		[[nodiscard]] bool loadOneXml(const std::string& xmlFilePath);

		// Text widgets only re-read their glyphs when told; setting the same font name again does that.
		static void refreshText(MyGUI::Widget* widget);
	public:
		FontManager(MyGuiRenderManager& renderManager, ResolutionManager& resolutionManager, platform::FileSystem& fileSystem, base::ICache& cache, base::StatusSink status) : renderManager_(renderManager), resolutionManager_(resolutionManager), fileSystem_(fileSystem), cache_(cache), status_(std::move(status)) {}

		FontManager(const FontManager&) = delete;
		FontManager& operator=(const FontManager&) = delete;

		[[nodiscard]] bool initialize();
		void cleanup();

		[[nodiscard]] bool loadFontXml(const std::string& xmlFilePath);

		// Adds a font file of a mod, or takes it away again. The fonts of every file stay through a reload.
		[[nodiscard]] bool addFontXml(const std::string& xmlFilePath);
		void removeFontXml(const std::string& xmlFilePath);

		// Loads the current fonts again, e.g. after the MyGUI resolution changed their scale, and refreshes every text widget.
		[[nodiscard]] bool reloadFonts();

		[[nodiscard]] base::ICache& getCache() const { return this->cache_; }
		[[nodiscard]] FT_Library& getFTLibrary() { return this->ftLibrary_; }
		[[nodiscard]] float getScaleFactor() const;
		[[nodiscard]] FontCharset getCharset(const std::string& fontName) const { return this->charsetRules_.resolve(fontName); }

		void flushPendingGlyphs();

		void publishStatus(const std::string& text) const;
	};
}
