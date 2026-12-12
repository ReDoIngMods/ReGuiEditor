#include "BlurManager.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Render/Common/Format.hpp>
#include <Render/Common/SamplerAddressMode.hpp>
#include <Render/Common/Viewport.hpp>

#include <Render/FullscreenPass.hpp>
#include <Render/ResourceManager.hpp>

#include <Render/Resources/RenderView.hpp>
#include <Render/Resources/ShaderResourceView.hpp>
#include <Render/Resources/Texture2D.hpp>

#include <algorithm>
#include <cstdint>
#include <string>

bool gamegui::BlurManager::createPass(rend::FullscreenPass& pass, const char* entrypoint, const char* debugName) {
	rend::FullscreenPassDesc passDesc;
	passDesc.pixelShader = "$RGE_DATA/Shaders/post_blur.hlsl";
	passDesc.pixelEntrypoint = entrypoint;
	passDesc.constantBufferSize = sizeof(BlurManager::BlurParameters);
	passDesc.debugName = debugName;

	if (!pass.init(this->resourceManager_, passDesc)) {
		LOG_ERROR(CATEGORY_GUI, "BlurManager::createRenderObjects: Failed to create fullscreen pass ({}).", debugName);
		return false;
	}

	return true;
}

bool gamegui::BlurManager::createRenderObjects() {
	rend::ResourceManager& resourceManager = this->resourceManager_;
	if (!this->createPass(this->copyPass_, "psMainCopy", "BlurManager::Copy"))
		return false;

	if (!this->createPass(this->blurHorizontalPass_, "psMainHorizontal", "BlurManager::BlurHorizontal"))
		return false;

	if (!this->createPass(this->blurVerticalPass_, "psMainVertical", "BlurManager::BlurVertical"))
		return false;

	this->samplerState_ = resourceManager.createLinearSamplerState(rend::SamplerAddressMode::Clamp);
	if (!this->samplerState_) {
		LOG_ERROR(CATEGORY_GUI, "BlurManager::createRenderObjects: Failed to create sampler state.");
		return false;
	}

	this->samplerState_->setDebugName("BlurManager::SamplerState");
	return true;
}

rend::RenderViewHandle gamegui::BlurManager::createRenderTarget(const std::string& name) const {
	rend::ResourceManager& resourceManager = this->resourceManager_;
	rend::Texture2DHandle texture = resourceManager.createTexture2D(this->lowWidth_, this->lowHeight_, rend::Format::RGBA8_UNORM, rend::Texture2DFlags::ShaderResource | rend::Texture2DFlags::RenderTarget);
	if (!texture) {
		LOG_ERROR(CATEGORY_GUI, "BlurManager::createRenderTarget: Failed to create texture for '{}'.", name.c_str());
		return nullptr;
	}
	texture->setDebugName("BlurManager " + name + " (Texture)");

	rend::RenderViewHandle renderView = resourceManager.createRenderView(texture);
	if (!renderView) {
		LOG_ERROR(CATEGORY_GUI, "BlurManager::createRenderTarget: Failed to create render view for '{}'.", name.c_str());
		return nullptr;
	}
	renderView->setDebugName("BlurManager " + name + " (RenderView)");
	return renderView;
}

bool gamegui::BlurManager::createRenderTargets() {
	this->captureView_ = this->createRenderTarget("Capture");
	if (!this->captureView_)
		return false;

	this->pingView_ = this->createRenderTarget("Ping");
	if (!this->pingView_)
		return false;

	this->pongView_ = this->createRenderTarget("Pong");
	return this->pongView_ != nullptr;
}

void gamegui::BlurManager::cleanupRenderTargets() {
	this->pongView_.reset();
	this->pingView_.reset();
	this->captureView_.reset();
}

bool gamegui::BlurManager::initialize(uint32_t fullWidth, uint32_t fullHeight, uint32_t downsample) {
	this->downsample_ = downsample ? downsample : 1;
	this->fullWidth_ = fullWidth;
	this->fullHeight_ = fullHeight;
	this->lowWidth_ = std::max<uint32_t>(1, fullWidth / this->downsample_);
	this->lowHeight_ = std::max<uint32_t>(1, fullHeight / this->downsample_);

	if (!this->createRenderObjects()) {
		LOG_ERROR(CATEGORY_GUI, "BlurManager::initialize: Failed to create render objects.");
		return false;
	}

	if (!this->createRenderTargets()) {
		LOG_ERROR(CATEGORY_GUI, "BlurManager::initialize: Failed to create render targets.");
		return false;
	}

	return true;
}

void gamegui::BlurManager::cleanup() {
	this->cleanupRenderTargets();

	this->samplerState_.reset();

	this->blurVerticalPass_.cleanup();
	this->blurHorizontalPass_.cleanup();
	this->copyPass_.cleanup();

	this->lowWidth_ = 0;
	this->lowHeight_ = 0;
	this->fullWidth_ = 0;
	this->fullHeight_ = 0;
}

bool gamegui::BlurManager::resize(uint32_t fullWidth, uint32_t fullHeight) {
	this->cleanupRenderTargets();

	this->fullWidth_ = fullWidth;
	this->fullHeight_ = fullHeight;
	this->lowWidth_ = std::max<uint32_t>(1, fullWidth / this->downsample_);
	this->lowHeight_ = std::max<uint32_t>(1, fullHeight / this->downsample_);

	if (!this->createRenderTargets()) {
		LOG_ERROR(CATEGORY_GUI, "BlurManager::resize: Failed to recreate render targets.");
		return false;
	}

	return true;
}

void gamegui::BlurManager::blurPass(const rend::ShaderResourceView* sourceView, rend::RenderView* destinationView, rend::FullscreenPass& pass, float texelSizeX, float texelSizeY) const {
	const BlurManager::BlurParameters parameters = {
		.texelSizeX = texelSizeX,
		.texelSizeY = texelSizeY
	};

	rend::FullscreenDrawParams params;
	params.target = destinationView;
	params.viewport = rend::Viewport::fromSize(static_cast<float>(this->lowWidth_), static_cast<float>(this->lowHeight_));
	params.constants = &parameters;
	params.shaderResourceViews = { sourceView };
	params.samplerStates = { this->samplerState_.get() };

	pass.draw(params);
}

void gamegui::BlurManager::captureAndBlur(const rend::ShaderResourceView* sourceView) {
	if (!this->pongView_ || !this->copyPass_.isValid() || !this->blurHorizontalPass_.isValid() || !this->blurVerticalPass_.isValid())
		return;

	const float texelSizeX = 1.0f / static_cast<float>(this->lowWidth_);
	const float texelSizeY = 1.0f / static_cast<float>(this->lowHeight_);

	this->blurPass(sourceView, this->captureView_.get(), this->copyPass_, 0.0f, 0.0f);
	this->blurPass(this->captureView_.get(), this->pingView_.get(), this->blurHorizontalPass_, texelSizeX, 0.0f);
	this->blurPass(this->pingView_.get(), this->pongView_.get(), this->blurVerticalPass_, 0.0f, texelSizeY);
}
