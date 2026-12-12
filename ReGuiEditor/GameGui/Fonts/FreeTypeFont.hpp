#pragma once
#include "FontCharset.hpp"

#include <Base/Cache/ICache.hpp>

#include <MyGui/MyGUI_FontData.h>
#include <MyGui/MyGUI_IFont.h>
#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_RTTI.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Version.h>
#include <MyGui/MyGUI_XmlDocument.h>

#include <freetype/freetype.h>
#include <freetype/fttypes.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace gamegui {
	class FontManager;
	struct FontCacheEntry;

	// FreeTypeFont is a heavly stripped down & modified version of MyGUI's ResourceTrueTypeFont implementation.

	struct FreeTypeFontProperties {
		std::string source = "";
		float size = 12.0f;
		float letterSpacing = 0.0f;

		// Properties below are calculated at runtime and cannot be set directly.

		int defaultHeight = 0;
	};

	class FreeTypeFont : public MyGUI::IFont, public MyGUI::ITextureInvalidateListener {
		MYGUI_RTTI_DERIVED(FreeTypeFont);

		static constexpr uint32_t FONT_CACHE_VERSION = 1;
		static constexpr int GLYPH_SPACING = 1;
		static constexpr float TAB_WIDTH = 8.0f;
		static constexpr float SELECTED_WIDTH = 1.0f;
		static constexpr float CURSOR_WIDTH = 2.0f;

		static constexpr uint8_t CHAR_MASK_BLACK = 0x00;
		static constexpr uint8_t CHAR_MASK_WHITE = 0xFF;
		static const std::map<const MyGUI::Char, const uint8_t> CHAR_MASK;

		static constexpr std::array<MyGUI::Char, 5> SPECIAL_CODE_POINTS = {
			static_cast<MyGUI::Char>(MyGUI::FontCodeType::Tab),
			static_cast<MyGUI::Char>(MyGUI::FontCodeType::Selected),
			static_cast<MyGUI::Char>(MyGUI::FontCodeType::SelectedBack),
			static_cast<MyGUI::Char>(MyGUI::FontCodeType::Cursor),
			static_cast<MyGUI::Char>(MyGUI::FontCodeType::NotDefined)
		};

		FontManager& fontManager_;
		FreeTypeFontProperties properties_;
		MyGUI::ITexture* textureFont_ = nullptr;

		MyGUI::GlyphInfo fallbackGlyphInfo_;

		typedef std::map<MyGUI::Char, MyGUI::GlyphInfo> GlyphMap;
		typedef std::map<MyGUI::Char, size_t> CharacterMap;
		typedef std::map<int, std::map<FT_UInt, MyGUI::GlyphInfo*>> GlyphHeightMap;

		CharacterMap characterMap_;
		GlyphMap glyphMap_;

		bool allowAll_ = false;
		std::set<MyGUI::Char> absentGlyphs_;
		mutable std::set<MyGUI::Char> pendingGlyphs_;

		FT_Face loadFontFace(const FT_Library& ftLibrary, std::vector<uint8_t>& outputFontBuffer);
		void autoWrapGlyphPosition(int glyphWidth, int textureWidth, int lineHeight, int& outputTextureX, int& outputTextureY);
		MyGUI::GlyphInfo createFaceGlyphInfo(MyGUI::Char codepoint, int fontAscent, FT_GlyphSlot glyph) const;

		int createGlyph(FT_UInt glyphIndex, const MyGUI::GlyphInfo& glyphInfo, FreeTypeFont::GlyphHeightMap& glyphHeightMap);
		int createFaceGlyph(FT_UInt glyphIndex, MyGUI::Char codepoint, int fontascent, const FT_Face& ftFace, FreeTypeFont::GlyphHeightMap& glyphHeightMap);

		void renderGlyphs(const FreeTypeFont::GlyphHeightMap& glyphHeightMap, const FT_Face& ftFace, uint8_t* textureBuffer, int textureWidth, int textureHeight);
		void renderGlyph(MyGUI::GlyphInfo& glyphInfo, uint8_t alpha, int lineHeight, uint8_t* textureBuffer, int textureWidth, int textureHeight, int& outputTextureX, int& outputTextureY, uint8_t* glyphBuffer = nullptr);

		[[nodiscard]] base::CacheKey getCacheKey() const;
		[[nodiscard]] bool loadFromCache();
		void storeToCache(const uint8_t* atlas, int atlasWidth, int atlasHeight);
		[[nodiscard]] uint8_t* lockTexture(int width, int height);

		void initialise();

		template<typename T>
		static void setMaxValue(T& value, const T& newValue);
	public:
		explicit FreeTypeFont(FontManager& fontManager) : fontManager_(fontManager) {}
		~FreeTypeFont() override;

		void deserialization(MyGUI::xml::ElementPtr node, MyGUI::Version version) override;

		const MyGUI::GlyphInfo* getGlyphInfo(MyGUI::Char character) const override;
		MyGUI::ITexture* getTextureFont() const override;
		int getDefaultHeight() const override;

		void textureInvalidate(MyGUI::ITexture* _texture) override;

		const FreeTypeFontProperties& getProperties() const { return this->properties_; }

		void setCharset(const FontCharset& charset);

		[[nodiscard]] bool flushPendingGlyphs();

		void addCodePoint(MyGUI::Char codepoint);
		void removeCodePoint(MyGUI::Char codepoint);
		void clearCodePoints();

		void addCodePointRnage(MyGUI::Char start, MyGUI::Char end);
		void removeCodePointRange(MyGUI::Char start, MyGUI::Char end);
	};
}
