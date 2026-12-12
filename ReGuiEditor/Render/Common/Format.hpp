#pragma once
#include <dxgiformat.h>

#include <cstdint>

namespace rend {
	enum class Format : uint8_t {
		Unknown,

		R8_UNORM,
		RG8_UNORM,
		RGBA8_UNORM,
		RGBA8_UNORM_SRGB,
		BGRA8_UNORM,
		BGRA8_UNORM_SRGB,

		R16_FLOAT,
		RG16_FLOAT,
		RGBA16_FLOAT,

		R32_FLOAT,
		RG32_FLOAT,
		RGB32_FLOAT,
		RGBA32_FLOAT,

		R11G11B10_FLOAT,
		RGB10A2_UNORM,

		D16_UNORM,
		D24_UNORM_S8_UINT,
		D32_FLOAT,
		D32_FLOAT_S8X24_UINT,

		R16_TYPELESS,
		R24G8_TYPELESS,
		R32_TYPELESS,
		R32G8X24_TYPELESS,

		R16_UNORM,
		R24_UNORM_X8_TYPELESS,
		R32_FLOAT_X8X24_TYPELESS,

		BC4_UNORM,
		BC5_UNORM,
		BC7_UNORM,
		BC7_UNORM_SRGB,

		R8_SNORM,
		R8_UINT,
		R8_SINT,
		RG8_SNORM,
		RG8_UINT,
		RG8_SINT,
		RGBA8_SNORM,
		RGBA8_UINT,
		RGBA8_SINT,

		R16_SNORM,
		R16_UINT,
		R16_SINT,
		RG16_UNORM,
		RG16_SNORM,
		RG16_UINT,
		RG16_SINT,
		RGBA16_UNORM,
		RGBA16_SNORM,
		RGBA16_UINT,
		RGBA16_SINT,

		R32_UINT,
		R32_SINT,
		RG32_UINT,
		RG32_SINT,
		RGB32_UINT,
		RGB32_SINT,
		RGBA32_UINT,
		RGBA32_SINT,

		RGB10A2_UINT,

		RGBA8_TYPELESS,
		BGRA8_TYPELESS,
		RGBA16_TYPELESS,
		RGBA32_TYPELESS,

		COUNT
	};

	enum class FormatType : uint8_t {
		Typeless,
		Unorm,
		Snorm,
		Uint,
		Sint,
		Float,
	};

	inline const char* getFormatTypeName(rend::FormatType type) {
		switch (type) {
		case rend::FormatType::Typeless: return "Typeless";
		case rend::FormatType::Unorm: return "Unorm";
		case rend::FormatType::Snorm: return "Snorm";
		case rend::FormatType::Uint: return "UInt";
		case rend::FormatType::Sint: return "SInt";
		case rend::FormatType::Float: return "Float";
		default: return "Unknown";
		}
	}

	struct FormatInfo {
		rend::Format format;
		DXGI_FORMAT dxgiFormat;

		rend::FormatType type;

		bool hasRed : 1;
		bool hasGreen : 1;
		bool hasBlue : 1;
		bool hasAlpha : 1;
		bool hasDepth : 1;
		bool hasStencil : 1;
		bool isSRGB : 1;

		uint8_t channelCount;

		uint8_t bytesPerBlock;
		uint8_t blockSize;

		const char* name;

		constexpr bool isCompressed() const { return this->blockSize > 1; }
		constexpr bool isDepthStencil() const { return this->hasDepth || this->hasStencil; }

		constexpr bool isColor() const { return this->hasRed || this->hasGreen || this->hasBlue || this->hasAlpha; }
		constexpr bool isLuminance() const { return this->hasRed && !this->hasGreen && !this->hasBlue && !this->hasAlpha; }

		constexpr bool isValid() const { return this->format != rend::Format::Unknown; }

		constexpr bool isVertexBufferCompatible() const { return this->isColor() && !this->isCompressed(); }
		constexpr bool isIndexBufferCompatible() const { return this->isColor() && !this->isCompressed() && (this->type == rend::FormatType::Uint || this->type == rend::FormatType::Sint); }

		constexpr bool isTextureCompatible() const {
			return this->isColor() || this->isDepthStencil();
		}
	};

	const rend::FormatInfo& getFormatInfo(rend::Format format);
	rend::Format getDepthViewFormat(rend::Format format);
	rend::Format getFormatFromDXGIFormat(DXGI_FORMAT dxgiFormat);
}