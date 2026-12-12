#include "InputLayout.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "../../Renderer.hpp"

#include "ShaderBlob.hpp"
#include "VertexShader.hpp"

#include <Windows.h>
#include <d3d11.h>
#include <d3dcommon.h>

#include <cstdint>

bool rend::InputLayout::init(const rend::InputLayoutDesc& inputElementDescs, rend::VertexShader* vertexShader) {
	if (!vertexShader) {
		LOG_ERROR(CATEGORY_RENDER, "Vertex shader is null!");
		return false;
	}

	ID3DBlob* rawBlob = vertexShader->getShaderBlob()->getBlob().get();
	HRESULT result = this->getRenderer().getD3D11Device().getDevice1()->CreateInputLayout(inputElementDescs.inputElementDescs.data(), static_cast<UINT>(inputElementDescs.inputElementDescs.size()), rawBlob->GetBufferPointer(), rawBlob->GetBufferSize(), this->inputLayout_.releaseAndGetAddressOf());
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to create input layout! HRESULT: 0x{:X}", static_cast<uint32_t>(result));
		return false;
	}

	this->inputLayoutDesc_ = inputElementDescs;
	this->vertexShader_ = vertexShader;
	return true;
}