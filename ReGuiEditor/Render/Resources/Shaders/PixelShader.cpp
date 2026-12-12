#include "PixelShader.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "ShaderResource.hpp"

#include "../../Common/RefCounter.hpp"

#include "../../Renderer.hpp"

#include <Windows.h>
#include <d3d11.h>
#include <d3dcommon.h>

#include <string>
#include <vector>

bool rend::PixelShader::init(const std::string& shaderName, const std::string& entrypoint, std::vector<std::string> macros) {
	this->shaderBlob_ = this->getRenderer().getShaderManager().loadBlob(shaderName, entrypoint, macros, rend::ShaderType::Pixel);
	if (!this->shaderBlob_) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to find or compile pixel shader: {}", shaderName.c_str());
		return false;
	}

	rend::RefCountPtr<ID3DBlob> rawBlob = this->shaderBlob_->getBlob();
	HRESULT result = this->getRenderer().getD3D11Device().getDevice1()->CreatePixelShader(rawBlob->GetBufferPointer(), rawBlob->GetBufferSize(), nullptr, this->pixelShader_.releaseAndGetAddressOf());
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to create pixel shader: {}", shaderName.c_str());
		return false;
	}

	return true;
}