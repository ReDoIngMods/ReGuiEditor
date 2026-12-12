#include "BlurSkinTexture.hpp"

#include "../Backend/MyGuiTexture.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_RenderFormat.h>
#include <MyGui/MyGUI_RenderManager.h>

#include <Render/ResourceManager.hpp>

#include <string>

bool gamegui::BlurSkinTexture::initialize(const std::string& name, int width, int height) {
	this->name_ = name;

	MyGUI::ITexture* texture = MyGUI::RenderManager::getInstance().createTexture(name);
	if (!texture) {
		LOG_ERROR(CATEGORY_GUI, "BlurSkinTexture::initialize: Failed to create MyGUI texture '{}'.", name.c_str());
		return false;
	}

	this->texture_ = static_cast<MyGuiTexture*>(texture);
	return this->resize(width, height);
}

void gamegui::BlurSkinTexture::cleanup() {
	this->renderView_.reset();

	if (this->texture_) {
		MyGUI::RenderManager::getInstance().destroyTexture(this->texture_);
		this->texture_ = nullptr;
	}
}

bool gamegui::BlurSkinTexture::resize(int width, int height) {
	if (!this->texture_)
		return false;

	this->renderView_.reset();
	this->texture_->createManual(width, height, MyGUI::TextureUsage::RenderTarget, MyGUI::PixelFormat::R8G8B8A8);

	if (!this->texture_->getTexture()) {
		LOG_ERROR(CATEGORY_GUI, "BlurSkinTexture::resize: Failed to create {}x{} texture '{}'.", width, height, this->name_.c_str());
		return false;
	}

	this->renderView_ = this->resourceManager_.createRenderView(this->texture_->getTexture());
	if (!this->renderView_) {
		LOG_ERROR(CATEGORY_GUI, "BlurSkinTexture::resize: Failed to create render view for '{}'.", this->name_.c_str());
		return false;
	}

	this->renderView_->setDebugName("BlurrySubSkin composite \"{}\" (RenderView)", this->name_.c_str());
	return true;
}
