#include "BackgroundImageHelper.hpp"

#include "../Backend/MyGuiTexture.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <MyGui/MyGUI_RenderManager.h>

#include <Render/Common/SamplerAddressMode.hpp>
#include <Render/Common/Viewport.hpp>

#include <Render/FullscreenPass.hpp>
#include <Render/ResourceManager.hpp>

#include <Render/Resources/RenderView.hpp>

#include <string>

bool gamegui::BackgroundImageHelper::initialize() {
	rend::ResourceManager& resourceManager = this->resourceManager_;

	rend::FullscreenPassDesc passDesc;
	passDesc.pixelShader = "$RGE_DATA/Shaders/gui_background.hlsl";
	passDesc.constantBufferSize = sizeof(ConstantBufferData);
	passDesc.debugName = "BackgroundImage";

	if (!this->fullscreenPass_.init(resourceManager, passDesc)) {
		LOG_ERROR(CATEGORY_GUI, "BackgroundImageHelper::initialize: Failed to create fullscreen pass.");
		return false;
	}

	this->samplerState_ = resourceManager.createLinearSamplerState(rend::SamplerAddressMode::Wrap);
	if (!this->samplerState_) {
		LOG_ERROR(CATEGORY_GUI, "BackgroundImageHelper::initialize: Failed to create sampler state.");
		return false;
	}
	this->samplerState_->setDebugName("BackgroundImage::SamplerState");

	return true;
}

void gamegui::BackgroundImageHelper::cleanup() {
	this->samplerState_.reset();
	this->fullscreenPass_.cleanup();
}

void gamegui::BackgroundImageHelper::setBackgroundTexture(const std::string& texturePath) {
	if (this->backgroundTexture_)
		this->backgroundTexture_ = nullptr;

	if (texturePath.empty())
		return;

	this->backgroundTexture_ = dynamic_cast<MyGuiTexture*>(MyGUI::RenderManager::getInstance().getTexture(texturePath));
	if (!this->backgroundTexture_) {
		this->backgroundTexture_ = dynamic_cast<MyGuiTexture*>(MyGUI::RenderManager::getInstance().createTexture(texturePath));
		if (!this->backgroundTexture_) {
			LOG_ERROR(CATEGORY_GUI, "BackgroundImageHelper::setBackgroundTexture: Failed to load texture '{}'.", texturePath.c_str());
			return;
		}

		this->backgroundTexture_->loadFromFile(texturePath);
	}
}

void gamegui::BackgroundImageHelper::render(rend::RenderView* renderView, float width, float height) {
	if (!this->backgroundTexture_ || !this->fullscreenPass_.isValid())
		return;

	ConstantBufferData cbData{};
	cbData.screenResolution[0] = width;
	cbData.screenResolution[1] = height;
	cbData.imageResolution[0] = static_cast<float>(this->backgroundTexture_->getWidth());
	cbData.imageResolution[1] = static_cast<float>(this->backgroundTexture_->getHeight());

	rend::FullscreenDrawParams params;
	params.target = renderView;
	params.viewport = rend::Viewport::fromSize(width, height);
	params.constants = &cbData;
	params.shaderResourceViews = { this->backgroundTexture_->getTexture().get() };
	params.samplerStates = { this->samplerState_.get() };

	this->fullscreenPass_.draw(params);
}
