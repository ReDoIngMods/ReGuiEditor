#include "RenderView.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "../Common/RefCounter.hpp"

#include "../Renderer.hpp"

#include "Texture2D.hpp"

#include <Windows.h>
#include <d3d11.h>
#include <d3d11_1.h>

#include <cstdint>

bool rend::RenderView::init(rend::Texture2D* texture) {
	if (!texture) {
		LOG_ERROR(CATEGORY_RENDER, "Texture is null");
		return false;
	}

	rend::RefCountPtr<ID3D11Device1> device = this->getRenderer().getD3D11Device().getDevice1();
	HRESULT result = device->CreateRenderTargetView(texture->getTexture(), nullptr, this->renderTargetView_.releaseAndGetAddressOf());
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to create render target view! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
		return false;
	}

	this->isShaderResourceViewSupported_ = false;
	if (texture->getFlags() & rend::Texture2DFlags::ShaderResource) {
		result = device->CreateShaderResourceView(texture->getTexture(), nullptr, this->shaderResourceView_.releaseAndGetAddressOf());
		if (FAILED(result)) {
			LOG_ERROR(CATEGORY_RENDER, "Failed to create shader resource view! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));

			this->renderTargetView_.reset();
			return false;
		}

		this->isShaderResourceViewSupported_ = true;
	}

	this->texture_ = texture;
	return true;
}