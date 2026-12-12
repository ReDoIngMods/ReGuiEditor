#pragma once

namespace rend {
	enum class BlendMode {
		Zero = 1,          // D3D11_BLEND_ZERO
		One = 2,           // D3D11_BLEND_ONE
		SrcColor = 3,      // D3D11_BLEND_SRC_COLOR
		InvSrcColor = 4,   // D3D11_BLEND_INV_SRC_COLOR
		SrcAlpha = 5,      // D3D11_BLEND_SRC_ALPHA
		InvSrcAlpha = 6,   // D3D11_BLEND_INV_SRC_ALPHA
		DestAlpha = 7,     // D3D11_BLEND_DEST_ALPHA
		InvDestAlpha = 8,  // D3D11_BLEND_INV_DEST_ALPHA
		DestColor = 9,     // D3D11_BLEND_DEST_COLOR
		InvDestColor = 10, // D3D11_BLEND_INV_DEST_COLOR
		SrcAlphaSat = 11,  // D3D11_BLEND_SRC_ALPHA_SAT
		Src1Color = 16,    // D3D11_BLEND_SRC1_COLOR
		InvSrc1Color = 17  // D3D11_BLEND_INV_SRC1_COLOR
	};

	inline static const char* blendModeToString(rend::BlendMode blendMode) {
		switch (blendMode) {
		case rend::BlendMode::Zero:         return "Zero";
		case rend::BlendMode::One:          return "One";
		case rend::BlendMode::SrcColor:     return "Source Color";
		case rend::BlendMode::InvSrcColor:  return "Inverse Source Color";
		case rend::BlendMode::SrcAlpha:     return "Source Alpha";
		case rend::BlendMode::InvSrcAlpha:  return "Inverse Source Alpha";
		case rend::BlendMode::DestAlpha:    return "Destination Alpha";
		case rend::BlendMode::InvDestAlpha: return "Inverse Destination Alpha";
		case rend::BlendMode::DestColor:    return "Destination Color";
		case rend::BlendMode::InvDestColor: return "Inverse Destination Color";
		case rend::BlendMode::SrcAlphaSat:  return "Source Alpha Saturation";
		case rend::BlendMode::Src1Color:    return "Second Source Color";
		case rend::BlendMode::InvSrc1Color: return "Inverse Second Source Color";
		default: return "Unknown";
		}
	}
}