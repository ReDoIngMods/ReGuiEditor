#include "BlurrySubSkinRenderer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Render/Common/SamplerAddressMode.hpp>
#include <Render/Common/Viewport.hpp>
#include <Render/FullscreenPass.hpp>
#include <Render/ResourceManager.hpp>
#include <Render/Resources/RenderView.hpp>
#include <Render/Resources/ShaderResourceView.hpp>

#include <MyGui/MyGUI_Types.h>

bool gamegui::BlurrySubSkinRenderer::initialize() {
	if (this->fullscreenPass_.isValid())
		return true;

	rend::ResourceManager& resourceManager = this->resourceManager_;

	rend::FullscreenPassDesc passDesc;
	passDesc.pixelShader = "$RGE_DATA/Shaders/gui_blur_background.hlsl";
	passDesc.constantBufferSize = sizeof(ConstantBufferData);
	passDesc.debugName = "BlurrySubSkin";

	this->samplerState_ = resourceManager.createLinearSamplerState(rend::SamplerAddressMode::Clamp);

	if (!this->fullscreenPass_.init(resourceManager, passDesc) || !this->samplerState_) {
		LOG_ERROR(CATEGORY_GUI, "BlurrySubSkinRenderer::initialize: Failed to create render resources.");

		this->cleanup();
		return false;
	}

	this->samplerState_->setDebugName("BlurrySubSkin::SamplerState");

	return true;
}

void gamegui::BlurrySubSkinRenderer::cleanup() {
	this->samplerState_.reset();
	this->fullscreenPass_.cleanup();
}

void gamegui::BlurrySubSkinRenderer::composite(const rend::ShaderResourceView* backdropView, const MyGUI::FloatRect& backdropUV, const rend::ShaderResourceView* atlasView, const MyGUI::FloatRect& atlasUV, rend::RenderView* destinationView, int destinationWidth, int destinationHeight) {
	if (!this->fullscreenPass_.isValid() || !destinationView)
		return;

	ConstantBufferData data;
	data.backdropUV[0] = backdropUV.left;
	data.backdropUV[1] = backdropUV.top;
	data.backdropUV[2] = backdropUV.right;
	data.backdropUV[3] = backdropUV.bottom;
	data.atlasUV[0] = atlasUV.left;
	data.atlasUV[1] = atlasUV.top;
	data.atlasUV[2] = atlasUV.right;
	data.atlasUV[3] = atlasUV.bottom;

	rend::FullscreenDrawParams params;
	params.target = destinationView;
	params.viewport = rend::Viewport::fromSize(static_cast<float>(destinationWidth), static_cast<float>(destinationHeight));
	params.constants = &data;
	params.shaderResourceViews = { backdropView, atlasView };
	params.samplerStates = { this->samplerState_.get() };

	this->fullscreenPass_.draw(params);
}
