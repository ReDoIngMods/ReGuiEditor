#include "DepthView.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "../Renderer.hpp"

#include <Windows.h>
#include <d3d11.h>
#include <d3d11_1.h>

#include <cstdint>

bool rend::DepthView::init(rend::Texture2D* texture) {
	if (!texture) {
		LOG_ERROR(CATEGORY_RENDER, "Texture is null");
		return false;
	}

	if (!(texture->getFlags() & rend::Texture2DFlags::DepthStencil)) {
		LOG_ERROR(CATEGORY_RENDER, "The texture was not made for depth");
		return false;
	}

	rend::RefCountPtr<ID3D11Device1> device = this->getRenderer().getD3D11Device().getDevice1();
	const HRESULT result = device->CreateDepthStencilView(texture->getTexture(), nullptr, this->depthStencilView_.releaseAndGetAddressOf());
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to create depth stencil view! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
		return false;
	}

	this->texture_ = texture;
	return true;
}
