#include "MyGuiRenderTexture.hpp"

#include "MyGuiRenderManager.hpp"
#include "MyGuiTexture.hpp"
#include "SceneChanges.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Render/D3D11Device.hpp>
#include <Render/ResourceManager.hpp>

#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_IVertexBuffer.h>

#include <cstddef>

gamegui::MyGuiRenderTexture::MyGuiRenderTexture(MyGuiTexture* texture, MyGuiRenderManager& renderManager) : texture_(texture), renderManager_(renderManager) {
	const float width = static_cast<float>(texture->getWidth());
	const float height = static_cast<float>(texture->getHeight());

	this->renderTargetInfo_.maximumDepth = 0.0f;
	this->renderTargetInfo_.hOffset = 0.0f;
	this->renderTargetInfo_.vOffset = 0.0f;
	this->renderTargetInfo_.aspectCoef = height / width;
	this->renderTargetInfo_.pixScaleX = 1.0f / width;
	this->renderTargetInfo_.pixScaleY = 1.0f / height;

	rend::ResourceManager& resourceManager = this->renderManager_.getRenderer().getResourceManager();
	this->renderView_ = resourceManager.createRenderView(texture->getTexture());
	if (this->renderView_)
		this->renderView_->setDebugName("MyGUI::RTTexture \"{}\" (RenderView)", texture->getName());
	else
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderTexture: Failed to create render view for texture '{}'.", texture->getName().c_str());

	this->pipelineContext_ = resourceManager.createPipelineContext();
	if (this->pipelineContext_)
		this->pipelineContext_->setDebugName("MyGUI::RTTexture \"{}\" (PipelineContext)", texture->getName());
	else
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderTexture: Failed to create pipeline context for texture '{}'.", texture->getName().c_str());
}

void gamegui::MyGuiRenderTexture::begin() {
	if (!this->renderView_ || !this->pipelineContext_)
		return;

	if (!this->pipelineContext_->begin()) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderTexture::begin: Failed to begin pipeline context.");
		return;
	}

	this->isActive_ = true;
	SceneChanges::mark();

	constexpr float transparent[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	this->renderManager_.getRenderer().getD3D11Device().getDeviceContext1()->ClearRenderTargetView(this->renderView_->getRenderTargetView(), transparent);

	this->renderManager_.setupContext(*this->pipelineContext_, this->renderView_, static_cast<float>(this->texture_->getWidth()), static_cast<float>(this->texture_->getHeight()));
}

void gamegui::MyGuiRenderTexture::end() {
	if (!this->isActive_)
		return;

	this->isActive_ = false;

	if (!this->pipelineContext_->end())
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderTexture::end: Failed to end pipeline context.");
}

void gamegui::MyGuiRenderTexture::doRender(MyGUI::IVertexBuffer* _buffer, MyGUI::ITexture* _texture, size_t _count) {
	if (this->isActive_)
		this->renderManager_.drawBatch(*this->pipelineContext_, _buffer, _texture, _count);
}
