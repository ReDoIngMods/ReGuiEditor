#pragma once
#include <Base/Cache/CacheSerializable.hpp>

#include <cstdint>
#include <vector>

namespace gamegui {
	struct CachedGlyph {
		uint32_t codePoint = 0;
		float width = 0.0f;
		float height = 0.0f;
		float advance = 0.0f;
		float bearingX = 0.0f;
		float bearingY = 0.0f;
		float left = 0.0f;
		float top = 0.0f;
		float right = 0.0f;
		float bottom = 0.0f;
	};

	struct FontCacheEntry final : base::CacheSerializable {
		int32_t defaultHeight = 0;
		uint32_t atlasWidth = 0;
		uint32_t atlasHeight = 0;
		std::vector<CachedGlyph> glyphs;
		std::vector<uint32_t> absentCodePoints;
		std::vector<uint8_t> atlas;

		void bind(base::CacheArchive& archive) override {
			archive.field(this->defaultHeight);
			archive.field(this->atlasWidth);
			archive.field(this->atlasHeight);
			archive.field(this->glyphs);
			archive.field(this->absentCodePoints);
			archive.field(this->atlas);
		}
	};
}
