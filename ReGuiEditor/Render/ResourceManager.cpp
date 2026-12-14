#include "ResourceManager.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "Common/BlendMode.hpp"
#include "Common/BlendOperand.hpp"
#include "Common/ComparisonFunction.hpp"
#include "Common/CullingMode.hpp"
#include "Common/Format.hpp"
#include "Common/SamplerAddressMode.hpp"
#include "Common/SamplerFilter.hpp"

#include "Resources/SwapChain.hpp"

#include "Resources/Buffers/ConstantBuffer.hpp"
#include "Resources/Buffers/IndexBuffer.hpp"
#include "Resources/Buffers/VertexBuffer.hpp"

#include "Resources/BlendState.hpp"
#include "Resources/DepthStencilState.hpp"
#include "Resources/PipelineContext.hpp"
#include "Resources/RasterizerState.hpp"
#include "Resources/SamplerState.hpp"

#include "Resources/RenderView.hpp"
#include "Resources/Texture2D.hpp"

#include "Resources/Resource.hpp"

#include "Resources/Shaders/InputLayout.hpp"
#include "Resources/Shaders/PixelShader.hpp"
#include "Resources/Shaders/VertexShader.hpp"

#include <d3d11.h>

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

bool rend::ResourceManager::registerResource(rend::Resource* resource) {
	std::lock_guard<std::mutex> lock(this->resourcesMutex_);

	auto iterator = std::find(this->resources_.begin(), this->resources_.end(), resource);
	if (iterator != this->resources_.end())
		return false;

	resource->owner_ = this;
	this->resources_.push_back(resource);
	return true;
}

bool rend::ResourceManager::unregisterResource(rend::Resource* resource) {
	std::lock_guard<std::mutex> lock(this->resourcesMutex_);

	auto iterator = std::find(this->resources_.begin(), this->resources_.end(), resource);
	if (iterator == this->resources_.end())
		return false;

	this->resources_.erase(iterator);
	return true;
}

void rend::ResourceManager::cleanup() {
	std::vector<rend::Resource*> leaked;
	{
		std::lock_guard<std::mutex> lock(this->resourcesMutex_);
		leaked.swap(this->resources_);
	}

	for (rend::Resource* resource : leaked) {
		LOG_WARNING(CATEGORY_RENDER, "!!! LEAK !!! Resource \"{}\" was not released before shutdown!", resource->getTypeName());
		resource->owner_ = nullptr;
	}
}

rend::SwapChainHandle rend::ResourceManager::createSwapChain(void* window) {
	return this->createResource<rend::SwapChain>(window);
}

rend::Texture2DHandle rend::ResourceManager::createTexture2D(uint32_t width, uint32_t height, rend::Format format, rend::Texture2DFlags flags) {
	return this->createResource<rend::Texture2D>(width, height, format, flags);
}

rend::Texture2DHandle rend::ResourceManager::createTexture2DNative(ID3D11Texture2D* nativeTexture) {
	return this->createResourceWith<rend::Texture2D>([&](rend::Texture2D& texture) { return texture.initFromNative(nativeTexture); });
}

rend::RenderViewHandle rend::ResourceManager::createRenderView(rend::Texture2D* texture) {
	return this->createResource<rend::RenderView>(texture);
}

rend::DepthViewHandle rend::ResourceManager::createDepthView(rend::Texture2D* texture) {
	return this->createResource<rend::DepthView>(texture);
}

rend::VertexShaderHandle rend::ResourceManager::createVertexShader(const std::string& shaderName, const std::string& entrypoint, std::vector<std::string> macros) {
	return this->createResource<rend::VertexShader>(shaderName, entrypoint, std::move(macros));
}

rend::PixelShaderHandle rend::ResourceManager::createPixelShader(const std::string& shaderName, const std::string& entrypoint, std::vector<std::string> macros) {
	return this->createResource<rend::PixelShader>(shaderName, entrypoint, std::move(macros));
}

rend::InputLayoutHandle rend::ResourceManager::createInputLayout(const rend::InputLayoutDesc& inputElementDescs, rend::VertexShader* vertexShader) {
	return this->createResource<rend::InputLayout>(inputElementDescs, vertexShader);
}

rend::IndexBufferHandle rend::ResourceManager::createIndexBuffer(rend::IndexBufferFormat format, uint32_t indexCount, const void* initialData) {
	return this->createResource<rend::IndexBuffer>(format, indexCount, initialData);
}

rend::VertexBufferHandle rend::ResourceManager::createVertexBuffer(uint32_t vertexSize, uint32_t vertexCount, const void* initialData) {
	return this->createResource<rend::VertexBuffer>(vertexSize, vertexCount, initialData);
}

rend::ConstantBufferHandle rend::ResourceManager::createConstantBuffer(uint32_t bufferSize, const void* initialData) {
	return this->createResource<rend::ConstantBuffer>(bufferSize, initialData);
}

rend::RasterizerStateHandle rend::ResourceManager::createRasterizerState(const rend::RasterizerDesc& desc) {
	return this->createResource<rend::RasterizerState>(desc);
}

rend::RasterizerStateHandle rend::ResourceManager::createDefaultRasterizerState() {
	rend::RasterizerDesc desc;
	desc.cullMode = rend::CullingMode::Back;
	desc.depthClip = true;
	desc.multisample = false;
	desc.antialiasedLines = false;

	return this->createRasterizerState(desc);
}

rend::BlendStateHandle rend::ResourceManager::createBlendState(const rend::BlendDesc& desc) {
	return this->createResource<rend::BlendState>(desc);
}

rend::BlendStateHandle rend::ResourceManager::createDefaultBlendState() {
	rend::BlendDesc desc;
	desc.alphaToCoverage = false;

	for (rend::BlendDesc::RenderTargetBlendDesc& renderTarget : desc.renderTargets) {
		renderTarget.blendEnable = true;

		renderTarget.srcBlend = rend::BlendMode::SrcAlpha;
		renderTarget.destBlend = rend::BlendMode::InvSrcAlpha;
		renderTarget.blendOperand = rend::BlendOperand::Add;

		renderTarget.srcAlphaBlend = rend::BlendMode::One;
		renderTarget.destAlphaBlend = rend::BlendMode::InvSrcAlpha;
		renderTarget.alphaBlendOperand = rend::BlendOperand::Add;

		renderTarget.renderTargetWriteMask = rend::ColorWriteMask::All;
	}

	return this->createBlendState(desc);
}

rend::SamplerStateHandle rend::ResourceManager::createSamplerState(const rend::SamplerDesc& desc) {
	return this->createResource<rend::SamplerState>(desc);
}

rend::SamplerDesc rend::ResourceManager::makeSamplerDesc(rend::SamplerFilter filter, rend::SamplerAddressMode addressMode) {
	rend::SamplerDesc desc;
	desc.filter = filter;
	desc.addressU = addressMode;
	desc.addressV = addressMode;
	desc.addressW = addressMode;

	return desc;
}

rend::SamplerStateHandle rend::ResourceManager::createLinearSamplerState(rend::SamplerAddressMode addressMode) {
	return this->createSamplerState(rend::ResourceManager::makeSamplerDesc(rend::SamplerFilter::Linear, addressMode));
}

rend::SamplerStateHandle rend::ResourceManager::createPointSamplerState(rend::SamplerAddressMode addressMode) {
	return this->createSamplerState(rend::ResourceManager::makeSamplerDesc(rend::SamplerFilter::Point, addressMode));
}

rend::SamplerStateHandle rend::ResourceManager::createAnisotropicSamplerState(rend::SamplerAddressMode addressMode, uint32_t maxAnisotropy) {
	rend::SamplerDesc desc = rend::ResourceManager::makeSamplerDesc(rend::SamplerFilter::Anisotropic, addressMode);
	desc.maxAnisotropy = maxAnisotropy;

	return this->createSamplerState(desc);
}

rend::DepthStencilStateHandle rend::ResourceManager::createDepthStencilState(const rend::DepthStencilDesc& desc) {
	return this->createResource<rend::DepthStencilState>(desc);
}

rend::DepthStencilStateHandle rend::ResourceManager::createDefaultDepthStencilState() {
	rend::DepthStencilDesc desc;
	desc.depthEnable = true;
	desc.depthWriteMask = true;
	desc.depthFunc = rend::ComparisonFunction::Less;
	desc.stencilEnable = false;
	desc.stencilReadMask = 0xFF;
	desc.stencilWriteMask = 0xFF;

	return this->createDepthStencilState(desc);
}

rend::PipelineContextHandle rend::ResourceManager::createPipelineContext(const std::string&) {
	return this->createResource<rend::PipelineContext>();
}
