#include "FreeTypeFont.hpp"

#include "FontCacheEntry.hpp"
#include "FontManager.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/Cache/CacheStore.hpp>

#include <MyGui/MyGUI_Bitwise.h>
#include <MyGui/MyGUI_DataManager.h>
#include <MyGui/MyGUI_FontData.h>
#include <MyGui/MyGUI_IDataStream.h>
#include <MyGui/MyGUI_IFont.h>
#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_RenderFormat.h>
#include <MyGui/MyGUI_RenderManager.h>
#include <MyGui/MyGUI_StringUtility.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Version.h>
#include <MyGui/MyGUI_XmlDocument.h>

#include <freetype/freetype.h>
#include <freetype/ftimage.h>
#include <freetype/fttypes.h>
#include <freetype/tttables.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

template<typename T>
void gamegui::FreeTypeFont::setMaxValue(T& value, const T& newValue) {
	if (newValue > value)
		value = newValue;
}

const std::map<const MyGUI::Char, const uint8_t> gamegui::FreeTypeFont::CHAR_MASK = {
	{ static_cast<MyGUI::Char>(MyGUI::FontCodeType::Selected), static_cast<uint8_t>(0x88) },
	{ static_cast<MyGUI::Char>(MyGUI::FontCodeType::SelectedBack), static_cast<uint8_t>(0x60) },
	{ static_cast<MyGUI::Char>(MyGUI::FontCodeType::Cursor), static_cast<uint8_t>(0xFF) },
	{ static_cast<MyGUI::Char>(MyGUI::FontCodeType::Tab), static_cast<uint8_t>(0x00) }
};

FT_Face gamegui::FreeTypeFont::loadFontFace(const FT_Library& ftLibrary, std::vector<uint8_t>& outputFontBuffer) {
	outputFontBuffer.clear();

	MyGUI::DataManager& dataManager = MyGUI::DataManager::getInstance();
	MyGUI::IDataStream* dataStream = dataManager.getData(this->properties_.source);
	if (!dataStream) {
		LOG_ERROR(CATEGORY_GUI, "FreeTypeFont: Failed to open font source: {}", this->properties_.source.c_str());
		return nullptr;
	}

	const size_t fontBufferSize = static_cast<size_t>(dataStream->size());
	if (fontBufferSize == 0) {
		LOG_ERROR(CATEGORY_GUI, "FreeTypeFont: Font source is empty: {}", this->properties_.source.c_str());

		dataManager.freeData(dataStream);
		return nullptr;
	}

	std::vector<uint8_t> fontBuffer(fontBufferSize);
	dataStream->read(fontBuffer.data(), fontBufferSize);

	dataManager.freeData(dataStream);
	dataStream = nullptr;

	FT_Face ftFace = nullptr;
	if (FT_New_Memory_Face(ftLibrary, fontBuffer.data(), static_cast<FT_Long>(fontBufferSize), 0, &ftFace) != 0) {
		LOG_ERROR(CATEGORY_GUI, "FreeTypeFont: Failed to create font face from source: {}", this->properties_.source.c_str());
		return nullptr;
	}

	if (!(ftFace->face_flags & FT_FACE_FLAG_SCALABLE)) {
		LOG_ERROR(CATEGORY_GUI, "FreeTypeFont: Font face is not scalable: {}", this->properties_.source.c_str());

		FT_Done_Face(ftFace);
		return nullptr;
	}

	const FT_F26Dot6 ftSize = static_cast<FT_F26Dot6>(this->properties_.size * this->fontManager_.getScaleFactor() * 64.0f);
	if (FT_Set_Char_Size(ftFace, ftSize, 0, 96, 96) != 0) {
		LOG_ERROR(CATEGORY_GUI, "FreeTypeFont: Failed to set character size for font face: {}", this->properties_.source.c_str());

		FT_Done_Face(ftFace);
		return nullptr;
	}

	outputFontBuffer = std::move(fontBuffer);
	return ftFace;
}

void gamegui::FreeTypeFont::autoWrapGlyphPosition(int glyphWidth, int textureWidth, int lineHeight, int& outputTextureX, int& outputTextureY) {
	if (glyphWidth > 0 && outputTextureX + GLYPH_SPACING + glyphWidth > textureWidth) {
		outputTextureX = 0;
		outputTextureY += lineHeight + GLYPH_SPACING;
	}
}

MyGUI::GlyphInfo gamegui::FreeTypeFont::createFaceGlyphInfo(MyGUI::Char codepoint, int fontAscent, FT_GlyphSlot glyph) const {
	float width = 0.0f;
	float height = 0.0f;
	float bearingX = 0.0f;
	float bearingY = 0.0f;

	const FT_Bitmap& bitmap = glyph->bitmap;
	if (bitmap.buffer != nullptr && bitmap.width > 0 && bitmap.rows > 0 && bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
		width = static_cast<float>(bitmap.width);
		height = static_cast<float>(bitmap.rows);
		bearingX = static_cast<float>(glyph->bitmap_left);
		bearingY = static_cast<float>(glyph->bitmap_top);
	}

	const float advance = (glyph->advance.x / 64.0f) - bearingX + this->properties_.letterSpacing;

	return MyGUI::GlyphInfo(codepoint, width, height, advance, bearingX, std::floor(static_cast<float>(fontAscent) - bearingY));
}

int gamegui::FreeTypeFont::createGlyph(FT_UInt glyphIndex, const MyGUI::GlyphInfo& glyphInfo, FreeTypeFont::GlyphHeightMap& glyphHeightMap) {
	const int width = static_cast<int>(std::ceil(glyphInfo.width));
	const int height = static_cast<int>(std::ceil(glyphInfo.height));

	MyGUI::GlyphInfo& glyph = this->glyphMap_.insert_or_assign(glyphInfo.codePoint, glyphInfo).first->second;
	glyphHeightMap[height].insert(std::make_pair(glyphIndex, &glyph));

	return (width > 0) ? GLYPH_SPACING + width : 0;
}

int gamegui::FreeTypeFont::createFaceGlyph(FT_UInt glyphIndex, MyGUI::Char codepoint, int fontascent, const FT_Face& ftFace, FreeTypeFont::GlyphHeightMap& glyphHeightMap) {
	if (this->glyphMap_.find(codepoint) != this->glyphMap_.end())
		return 0;

	if (FT_Load_Glyph(ftFace, glyphIndex, FT_LOAD_DEFAULT | FT_LOAD_RENDER) != 0) {
		LOG_WARNING(CATEGORY_GUI, "FreeTypeFont: Failed to load glyph for code point {} in {}", codepoint, this->properties_.source.c_str());
		return 0;
	}

	return this->createGlyph(glyphIndex, this->createFaceGlyphInfo(codepoint, fontascent, ftFace->glyph), glyphHeightMap);
}

void gamegui::FreeTypeFont::renderGlyphs(const FreeTypeFont::GlyphHeightMap& glyphHeightMap, const FT_Face& ftFace, uint8_t* textureBuffer, int textureWidth, int textureHeight) {
	int textureX = 0;
	int textureY = 0;

	std::vector<uint8_t> packedBitmap;

	for (const auto& [lineHeight, glyphList] : glyphHeightMap) {
		for (const auto& [glyphIndex, glyphInfoPtr] : glyphList) {
			MyGUI::GlyphInfo& info = *glyphInfoPtr;

			const auto mask = CHAR_MASK.find(info.codePoint);
			if (mask != CHAR_MASK.end()) {
				this->renderGlyph(info, mask->second, lineHeight, textureBuffer, textureWidth, textureHeight, textureX, textureY);

				if (info.codePoint == static_cast<MyGUI::Char>(MyGUI::FontCodeType::Selected) || info.codePoint == static_cast<MyGUI::Char>(MyGUI::FontCodeType::SelectedBack)) {
					info.width = 0.0f;
					info.uvRect.right = info.uvRect.left;
				}

				continue;
			}

			const int glyphWidth = static_cast<int>(std::ceil(info.width));
			const int glyphHeight = static_cast<int>(std::ceil(info.height));

			packedBitmap.clear();

			if (glyphWidth > 0 && glyphHeight > 0 && FT_Load_Glyph(ftFace, glyphIndex, FT_LOAD_DEFAULT | FT_LOAD_RENDER) == 0) {
				const FT_Bitmap& bitmap = ftFace->glyph->bitmap;
				if (bitmap.buffer != nullptr && bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
					packedBitmap.assign(static_cast<size_t>(glyphWidth) * glyphHeight, CHAR_MASK_BLACK);

					const int copyWidth = std::min(glyphWidth, static_cast<int>(bitmap.width));
					const int copyRows = std::min(glyphHeight, static_cast<int>(bitmap.rows));

					for (int row = 0; row < copyRows; ++row) {
						const uint8_t* source = bitmap.pitch >= 0 ? bitmap.buffer + static_cast<size_t>(row) * bitmap.pitch : bitmap.buffer + static_cast<size_t>(bitmap.rows - 1 - row) * (-bitmap.pitch);
						memcpy(packedBitmap.data() + static_cast<size_t>(row) * glyphWidth, source, static_cast<size_t>(copyWidth));
					}
				}
			}

			this->renderGlyph(info, CHAR_MASK_WHITE, lineHeight, textureBuffer, textureWidth, textureHeight, textureX, textureY, packedBitmap.empty() ? nullptr : packedBitmap.data());
		}
	}
}

void gamegui::FreeTypeFont::renderGlyph(MyGUI::GlyphInfo& glyphInfo, uint8_t alpha, int lineHeight, uint8_t* textureBuffer, int textureWidth, int textureHeight, int& outputTextureX, int& outputTextureY, uint8_t* glyphBuffer) {
	const int width = static_cast<int>(std::ceil(glyphInfo.width));
	const int height = static_cast<int>(std::ceil(glyphInfo.height));

	this->autoWrapGlyphPosition(width, textureWidth, lineHeight, outputTextureX, outputTextureY);

	if (width > 0 && outputTextureX + width <= textureWidth && outputTextureY + height <= textureHeight) {
		for (int row = 0; row < height; ++row) {
			uint8_t* destination = textureBuffer + static_cast<size_t>(outputTextureY + row) * textureWidth + outputTextureX;

			if (glyphBuffer)
				std::memcpy(destination, glyphBuffer + static_cast<size_t>(row) * width, static_cast<size_t>(width));
			else
				std::memset(destination, alpha, static_cast<size_t>(width));
		}
	}

	glyphInfo.uvRect.left = static_cast<float>(outputTextureX) / textureWidth;
	glyphInfo.uvRect.top = static_cast<float>(outputTextureY) / textureHeight;
	glyphInfo.uvRect.right = static_cast<float>(outputTextureX + glyphInfo.width) / textureWidth;
	glyphInfo.uvRect.bottom = static_cast<float>(outputTextureY + glyphInfo.height) / textureHeight;

	outputTextureX += GLYPH_SPACING + width;
}

base::CacheKey gamegui::FreeTypeFont::getCacheKey() const {
	const float pixelSize = this->properties_.size * this->fontManager_.getScaleFactor();
	return { "Fonts", std::format("{}|{:.3f}|{:.3f}", this->properties_.source, pixelSize, this->properties_.letterSpacing), FONT_CACHE_VERSION };
}

// The texture object stays the same across rebuilds because text widgets keep a pointer to it.
uint8_t* gamegui::FreeTypeFont::lockTexture(int width, int height) {
	if (!this->textureFont_) {
		this->textureFont_ = MyGUI::RenderManager::getInstance().createTexture(MyGUI::utility::toString(reinterpret_cast<size_t>(this), "_TrueTypeFont"));
		this->textureFont_->setShader("FontShader");
		this->textureFont_->setInvalidateListener(this);
	}

	this->textureFont_->createManual(width, height, MyGUI::TextureUsage::Static | MyGUI::TextureUsage::Write, MyGUI::PixelFormat::L8);

	uint8_t* buffer = static_cast<uint8_t*>(this->textureFont_->lock(MyGUI::TextureUsage::Write));
	if (!buffer)
		LOG_ERROR(CATEGORY_GUI, "FreeTypeFont: Failed to lock texture for writing.");

	return buffer;
}

bool gamegui::FreeTypeFont::loadFromCache() {

	FontCacheEntry entry;
	if (!this->fontManager_.getCache().load(this->getCacheKey(), entry))
		return false;

	const size_t atlasSize = static_cast<size_t>(entry.atlasWidth) * entry.atlasHeight;
	if (entry.atlasWidth == 0 || entry.atlasHeight == 0 || entry.atlas.size() != atlasSize)
		return false;

	std::set<MyGUI::Char> known(entry.absentCodePoints.begin(), entry.absentCodePoints.end());
	for (const CachedGlyph& glyph : entry.glyphs)
		known.insert(glyph.codePoint);

	for (const auto& [codepoint, glyphIndex] : this->characterMap_) {
		if (!known.contains(codepoint))
			return false;
	}

	this->glyphMap_.clear();
	for (const CachedGlyph& glyph : entry.glyphs) {
		MyGUI::GlyphInfo info(glyph.codePoint, glyph.width, glyph.height, glyph.advance, glyph.bearingX, glyph.bearingY, MyGUI::FloatRect(glyph.left, glyph.top, glyph.right, glyph.bottom));
		this->glyphMap_.insert_or_assign(glyph.codePoint, info);
	}

	this->absentGlyphs_.insert(entry.absentCodePoints.begin(), entry.absentCodePoints.end());
	this->properties_.defaultHeight = entry.defaultHeight;

	uint8_t* textureBuffer = this->lockTexture(static_cast<int>(entry.atlasWidth), static_cast<int>(entry.atlasHeight));
	if (!textureBuffer)
		return false;

	std::memcpy(textureBuffer, entry.atlas.data(), atlasSize);
	this->textureFont_->unlock();

	const auto fallback = this->glyphMap_.find(static_cast<MyGUI::Char>(MyGUI::FontCodeType::NotDefined));
	if (fallback != this->glyphMap_.end())
		this->fallbackGlyphInfo_ = fallback->second;

	return true;
}

void gamegui::FreeTypeFont::storeToCache(const uint8_t* atlas, int atlasWidth, int atlasHeight) {
	FontCacheEntry entry;
	entry.defaultHeight = this->properties_.defaultHeight;
	entry.atlasWidth = static_cast<uint32_t>(atlasWidth);
	entry.atlasHeight = static_cast<uint32_t>(atlasHeight);
	entry.atlas.assign(atlas, atlas + static_cast<size_t>(atlasWidth) * atlasHeight);
	entry.absentCodePoints.assign(this->absentGlyphs_.begin(), this->absentGlyphs_.end());

	entry.glyphs.reserve(this->glyphMap_.size());
	for (const auto& [codepoint, info] : this->glyphMap_)
		entry.glyphs.push_back({ codepoint, info.width, info.height, info.advance, info.bearingX, info.bearingY, info.uvRect.left, info.uvRect.top, info.uvRect.right, info.uvRect.bottom });

	const std::filesystem::path dependencies[] = { MyGUI::DataManager::getInstance().getDataPath(this->properties_.source) };
	(void)this->fontManager_.getCache().store(this->getCacheKey(), dependencies, entry);
}

void gamegui::FreeTypeFont::initialise() {
	LOG_INFO(CATEGORY_GUI, "Loading Font: {}", this->mResourceName.c_str());
	this->fontManager_.publishStatus("Loading font: " + this->mResourceName);

	MyGUI::RenderManager& renderManager = MyGUI::RenderManager::getInstance();
	if (!renderManager.isFormatSupported(MyGUI::PixelFormat::L8, MyGUI::TextureUsage::Static | MyGUI::TextureUsage::Write)) {
		LOG_ERROR(CATEGORY_GUI, "FreeTypeFont: L8 texture format is not supported.");
		return;
	}

	if (this->loadFromCache())
		return;

	FT_Library& ftLibrary = this->fontManager_.getFTLibrary();

	std::vector<uint8_t> fontBuffer;
	FT_Face ftFace = this->loadFontFace(ftLibrary, fontBuffer);
	if (!ftFace) {
		LOG_ERROR(CATEGORY_GUI, "FreeTypeFont: Failed to load font face from source: {}", this->properties_.source.c_str());
		return;
	}

	std::unique_ptr<FT_FaceRec, decltype(&FT_Done_Face)> faceGuard(ftFace, &FT_Done_Face);

	this->glyphMap_.clear();

	for (const MyGUI::Char special : SPECIAL_CODE_POINTS)
		this->characterMap_.erase(special);

	int fontAscender = static_cast<int>(ftFace->size->metrics.ascender >> 6);
	int fontDescender = static_cast<int>(-ftFace->size->metrics.descender >> 6);

	TT_OS2* os2Table = static_cast<TT_OS2*>(FT_Get_Sfnt_Table(ftFace, FT_SFNT_OS2));
	if (os2Table && ftFace->units_per_EM != 0) {
		const int ppem = ftFace->size->metrics.y_ppem;
		const int unitsPerEM = ftFace->units_per_EM;

		setMaxValue<int>(fontAscender, os2Table->usWinAscent * ppem / unitsPerEM);
		setMaxValue<int>(fontDescender, os2Table->usWinDescent * ppem / unitsPerEM);

		setMaxValue<int>(fontAscender, os2Table->sTypoAscender * ppem / unitsPerEM);
		setMaxValue<int>(fontDescender, -os2Table->sTypoDescender * ppem / unitsPerEM);
	}

	this->properties_.defaultHeight = fontAscender + fontDescender;

	GlyphHeightMap glyphHeightMap;
	int textureWidth = 0;

	this->addCodePoint(' ');

	for (auto iterator = this->characterMap_.begin(); iterator != this->characterMap_.end();) {
		const MyGUI::Char codepoint = iterator->first;
		const FT_UInt glyphIndex = FT_Get_Char_Index(ftFace, codepoint);

		if (glyphIndex == 0) {
			this->absentGlyphs_.insert(codepoint);
			iterator = this->characterMap_.erase(iterator);
			continue;
		}

		iterator->second = glyphIndex;
		textureWidth += this->createFaceGlyph(glyphIndex, codepoint, fontAscender, ftFace, glyphHeightMap);
		++iterator;
	}

	FT_UInt nextGlyphIndex = static_cast<FT_UInt>(ftFace->num_glyphs);

	const float height = static_cast<float>(this->properties_.defaultHeight);
	textureWidth += this->createGlyph(nextGlyphIndex++, MyGUI::GlyphInfo(static_cast<MyGUI::Char>(MyGUI::FontCodeType::Tab), 0.0f, 0.0f, TAB_WIDTH, 0.0f, 0.0f), glyphHeightMap);
	textureWidth += this->createGlyph(nextGlyphIndex++, MyGUI::GlyphInfo(static_cast<MyGUI::Char>(MyGUI::FontCodeType::Selected), SELECTED_WIDTH, height, 0.0f, 0.0f, 0.0f), glyphHeightMap);
	textureWidth += this->createGlyph(nextGlyphIndex++, MyGUI::GlyphInfo(static_cast<MyGUI::Char>(MyGUI::FontCodeType::SelectedBack), SELECTED_WIDTH, height, 0.0f, 0.0f, 0.0f), glyphHeightMap);
	textureWidth += this->createGlyph(nextGlyphIndex++, MyGUI::GlyphInfo(static_cast<MyGUI::Char>(MyGUI::FontCodeType::Cursor), CURSOR_WIDTH, height, 0.0f, 0.0f, 0.0f), glyphHeightMap);

	textureWidth += this->createFaceGlyph(0, static_cast<MyGUI::Char>(MyGUI::FontCodeType::NotDefined), fontAscender, ftFace, glyphHeightMap);

	double averageGlyphHeight = 0.0;
	for (const auto& [glyphHeight, glyphList] : glyphHeightMap)
		averageGlyphHeight += static_cast<double>(glyphHeight) * static_cast<double>(glyphList.size());

	averageGlyphHeight /= static_cast<double>(this->glyphMap_.size());

	textureWidth = MyGUI::Bitwise::firstPO2From(textureWidth);
	int textureHeight = MyGUI::Bitwise::firstPO2From(static_cast<int>(std::ceil(averageGlyphHeight)) + GLYPH_SPACING);
	while (textureWidth > textureHeight) {
		textureWidth /= 2;
		textureHeight *= 2;
	}

	do {
		if (textureHeight > textureWidth * 2)
			textureWidth *= 2;

		int textureX = 0;
		int textureY = 0;

		for (const auto& [lineHeight, glyphList] : glyphHeightMap) {
			for (const auto& [glyphIndex, glyphInfo] : glyphList) {
				const int glyphWidth = static_cast<int>(std::ceil(glyphInfo->width));
				const int glyphHeight = static_cast<int>(std::ceil(glyphInfo->height));

				this->autoWrapGlyphPosition(glyphWidth, textureWidth, glyphHeight, textureX, textureY);

				if (glyphWidth > 0)
					textureX += GLYPH_SPACING + glyphWidth;

				if (textureY + glyphHeight > textureHeight)
					textureHeight = MyGUI::Bitwise::firstPO2From(textureY + glyphHeight);
			}
		}
	} while (textureHeight > textureWidth * 2);

	uint8_t* textureBuffer = this->lockTexture(textureWidth, textureHeight);
	if (!textureBuffer)
		return;

	memset(textureBuffer, CHAR_MASK_BLACK, static_cast<size_t>(textureWidth) * static_cast<size_t>(textureHeight));

	this->renderGlyphs(glyphHeightMap, ftFace, textureBuffer, textureWidth, textureHeight);

	this->storeToCache(textureBuffer, textureWidth, textureHeight);
	this->textureFont_->unlock();

	const auto fallback = this->glyphMap_.find(static_cast<MyGUI::Char>(MyGUI::FontCodeType::NotDefined));
	if (fallback != this->glyphMap_.end())
		this->fallbackGlyphInfo_ = fallback->second;
}

gamegui::FreeTypeFont::~FreeTypeFont() {
	if (this->textureFont_) {
		MyGUI::RenderManager& renderManager = MyGUI::RenderManager::getInstance();
		renderManager.destroyTexture(this->textureFont_);

		this->textureFont_ = nullptr;
	}
}

void gamegui::FreeTypeFont::deserialization(MyGUI::xml::ElementPtr node, MyGUI::Version version) {
	MyGUI::IFont::deserialization(node, version);

	const std::string resourceName = node->findAttribute("name");

	MyGUI::xml::ElementEnumerator child = node->getElementEnumerator();
	while (child.next()) {
		if (child->getName() == "Property") {
			const std::string key = child->findAttribute("key");
			const std::string value = child->findAttribute("value");

			if (key == "Source") {
				this->properties_.source = value;
			} else if (key == "Size") {
				this->properties_.size = MyGUI::utility::parseFloat(value);
			} else if (key == "LetterSpacing") {
				this->properties_.letterSpacing = MyGUI::utility::parseFloat(value);
			} else {
				LOG_WARNING(CATEGORY_GUI, "FreeTypeFont: Unknown property key: {} in {}", key.c_str(), resourceName.c_str());
			}
		}
	}

	this->setCharset(this->fontManager_.getCharset(resourceName));
	this->initialise();
}

const MyGUI::GlyphInfo* gamegui::FreeTypeFont::getGlyphInfo(MyGUI::Char character) const {
	const auto iterator = this->glyphMap_.find(character);
	if (iterator != this->glyphMap_.end())
		return &iterator->second;

	if (!this->allowAll_ && character >= 0x20 && !this->absentGlyphs_.contains(character))
		this->pendingGlyphs_.insert(character);

	return &this->fallbackGlyphInfo_;
}

MyGUI::ITexture* gamegui::FreeTypeFont::getTextureFont() const {
	return this->textureFont_;
}

int gamegui::FreeTypeFont::getDefaultHeight() const {
	return this->properties_.defaultHeight;
}

void gamegui::FreeTypeFont::textureInvalidate(MyGUI::ITexture* _texture) {
	this->glyphMap_.clear();
	this->initialise();
}

void gamegui::FreeTypeFont::setCharset(const FontCharset& charset) {
	this->characterMap_.clear();
	this->allowAll_ = charset.allowAll;

	if (charset.allowAll)
		this->addCodePointRnage(0, 0xFFFF);

	for (const uint32_t codepoint : charset.codePoints)
		this->addCodePoint(codepoint);
}

bool gamegui::FreeTypeFont::flushPendingGlyphs() {
	if (this->pendingGlyphs_.empty())
		return false;

	LOG_INFO(CATEGORY_GUI, "Font '{}' adds {} glyphs on demand.", this->mResourceName.c_str(), this->pendingGlyphs_.size());

	for (const MyGUI::Char codepoint : this->pendingGlyphs_)
		this->addCodePoint(codepoint);

	this->pendingGlyphs_.clear();
	this->glyphMap_.clear();
	this->initialise();
	return true;
}

void gamegui::FreeTypeFont::addCodePoint(MyGUI::Char codepoint) {
	this->characterMap_[codepoint] = 0;
}

void gamegui::FreeTypeFont::removeCodePoint(MyGUI::Char codepoint) {
	this->characterMap_.erase(codepoint);
}

void gamegui::FreeTypeFont::clearCodePoints() {
	this->characterMap_.clear();
}

void gamegui::FreeTypeFont::addCodePointRnage(MyGUI::Char start, MyGUI::Char end) {
	if (start > end) {
		LOG_WARNING(CATEGORY_GUI, "FreeTypeFont: Invalid code point range: start ({}) is greater than end ({}).", start, end);
		return;
	}

	auto hint = this->characterMap_.lower_bound(start);
	for (MyGUI::Char codepoint = start;; ++codepoint) {
		hint = this->characterMap_.insert_or_assign(hint, codepoint, 0);
		++hint;

		if (codepoint == end)
			break;
	}
}

void gamegui::FreeTypeFont::removeCodePointRange(MyGUI::Char start, MyGUI::Char end) {
	if (start > end) {
		LOG_WARNING(CATEGORY_GUI, "FreeTypeFont: Invalid code point range: start ({}) is greater than end ({}).", start, end);
		return;
	}

	this->characterMap_.erase(this->characterMap_.lower_bound(start), this->characterMap_.upper_bound(end));
}
