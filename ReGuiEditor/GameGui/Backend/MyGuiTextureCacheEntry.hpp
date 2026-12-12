#pragma once
#include <Base/Cache/CacheSerializable.hpp>

#include <cstdint>
#include <vector>

namespace gamegui {
	struct TextureCacheEntry final : base::CacheSerializable {
		uint32_t width = 0;
		uint32_t height = 0;
		std::vector<uint8_t> pixels;

		void bind(base::CacheArchive& archive) override {
			archive.field(this->width);
			archive.field(this->height);
			archive.field(this->pixels);
		}
	};
}
