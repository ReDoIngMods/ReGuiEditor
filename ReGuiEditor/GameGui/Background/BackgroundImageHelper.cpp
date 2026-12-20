#include "BackgroundImageHelper.hpp"

#include "../Backend/MyGuiTexture.hpp"

#include <Base/FileSystem/IFileSystem.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <MyGui/MyGUI_RenderManager.h>

#include <Render/Common/SamplerAddressMode.hpp>
#include <Render/Common/Viewport.hpp>

#include <Render/FullscreenPass.hpp>
#include <Render/ResourceManager.hpp>

#include <Render/Resources/RenderView.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace {
	// The picture of the game's loading screen.
	constexpr const char* GAME_TEXTURE = "gui_loadingscreen_creative.png";

	// The largest side a texture can have on Direct3D 11.
	constexpr int MAX_TEXTURE_SIDE = 16384;

	std::filesystem::path pathFromUtf8(const std::string& text) {
		return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
	}
}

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

	this->samplerState_ = resourceManager.createLinearSamplerState(rend::SamplerAddressMode::Clamp);
	if (!this->samplerState_) {
		LOG_ERROR(CATEGORY_GUI, "BackgroundImageHelper::initialize: Failed to create sampler state.");
		return false;
	}
	this->samplerState_->setDebugName("BackgroundImage::SamplerState");

	this->blankTexture_ = resourceManager.createTexture2D(1, 1, rend::Format::RGBA8_UNORM, rend::Texture2DFlags::ShaderResource);
	if (!this->blankTexture_) {
		LOG_ERROR(CATEGORY_GUI, "BackgroundImageHelper::initialize: Failed to create the blank texture.");
		return false;
	}

	constexpr uint8_t WHITE[4] = { 255, 255, 255, 255 };
	(void)this->blankTexture_->writeDataRegion(WHITE, sizeof(WHITE), 0, 0, 1, 1, sizeof(WHITE));
	return true;
}

void gamegui::BackgroundImageHelper::cleanup() {
	this->clearSources();
	this->blankTexture_.reset();
	this->samplerState_.reset();
	this->fullscreenPass_.cleanup();
}

void gamegui::BackgroundImageHelper::clearSources() {
	this->video_.reset();
	this->customTexture_.reset();
	this->gameTexture_ = nullptr;
}

void gamegui::BackgroundImageHelper::setGameTexture(const std::string& texturePath) {
	this->gameTexture_ = dynamic_cast<MyGuiTexture*>(MyGUI::RenderManager::getInstance().getTexture(texturePath));
	if (!this->gameTexture_) {
		this->gameTexture_ = dynamic_cast<MyGuiTexture*>(MyGUI::RenderManager::getInstance().createTexture(texturePath));
		if (!this->gameTexture_) {
			LOG_ERROR(CATEGORY_GUI, "BackgroundImageHelper::setGameTexture: Failed to load texture '{}'.", texturePath.c_str());
			return;
		}

		this->gameTexture_->loadFromFile(texturePath);
	}
}

bool gamegui::BackgroundImageHelper::loadImage(const std::string& path) {
	std::vector<uint8_t> fileData;
	if (!this->fileSystem_.readFile(pathFromUtf8(path), fileData)) {
		LOG_WARNING(CATEGORY_GUI, "The background image '{}' could not be read.", path.c_str());
		return false;
	}

	int width = 0;
	int height = 0;
	std::vector<uint8_t> pixels;
	if (!MyGuiTexture::decodeFile(fileData, width, height, pixels)) {
		LOG_WARNING(CATEGORY_GUI, "The background image '{}' is not a picture the editor can read.", path.c_str());
		return false;
	}

	if (width > MAX_TEXTURE_SIDE || height > MAX_TEXTURE_SIDE) {
		LOG_WARNING(CATEGORY_GUI, "The background image '{}' is {}x{}; the largest size is {}.", path.c_str(), width, height, MAX_TEXTURE_SIDE);
		return false;
	}

	this->customTexture_ = this->resourceManager_.createTexture2D(static_cast<uint32_t>(width), static_cast<uint32_t>(height), rend::Format::RGBA8_UNORM, rend::Texture2DFlags::ShaderResource);
	if (!this->customTexture_ || !this->customTexture_->writeDataRegion(pixels.data(), pixels.size(), 0, 0, static_cast<uint32_t>(width), static_cast<uint32_t>(height), static_cast<uint32_t>(width) * 4)) {
		LOG_WARNING(CATEGORY_GUI, "The background image '{}' could not be put on the GPU.", path.c_str());
		this->customTexture_.reset();
		return false;
	}

	return true;
}

bool gamegui::BackgroundImageHelper::loadVideo(const std::string& path, int maxHeight) {
	auto video = std::make_unique<BackgroundVideo>();

	std::string error;
	if (!video->open(path, maxHeight, error)) {
		LOG_WARNING(CATEGORY_GUI, "The background video '{}' did not open: {}", path.c_str(), error.c_str());
		return false;
	}

	this->customTexture_ = this->resourceManager_.createTexture2D(static_cast<uint32_t>(video->getWidth()), static_cast<uint32_t>(video->getHeight()), rend::Format::RGBA8_UNORM, rend::Texture2DFlags::ShaderResource);
	if (!this->customTexture_) {
		LOG_WARNING(CATEGORY_GUI, "The background video '{}' could not get a texture.", path.c_str());
		return false;
	}

	video->setPaused(this->suspended_);
	this->video_ = std::move(video);
	return true;
}

void gamegui::BackgroundImageHelper::apply(const BackgroundSettings& settings) {
	const bool sourceChanged = !this->hasSettings_
		|| settings.mode != this->settings_.mode
		|| (settings.mode == BackgroundMode::Image && settings.imagePath != this->settings_.imagePath)
		|| (settings.mode == BackgroundMode::Video && (settings.videoPath != this->settings_.videoPath || settings.videoMaxHeight != this->settings_.videoMaxHeight));

	this->settings_ = settings;
	this->hasSettings_ = true;

	if (!sourceChanged)
		return;

	this->clearSources();

	switch (settings.mode) {
	case BackgroundMode::Game:
		this->setGameTexture(GAME_TEXTURE);
		break;
	case BackgroundMode::Image:
		if (!settings.imagePath.empty())
			(void)this->loadImage(settings.imagePath);
		break;
	case BackgroundMode::Video:
		if (!settings.videoPath.empty())
			(void)this->loadVideo(settings.videoPath, settings.videoMaxHeight);
		break;
	case BackgroundMode::Color:
		break;
	}
}

void gamegui::BackgroundImageHelper::setSuspended(bool suspended) {
	this->suspended_ = suspended;
	if (this->video_)
		this->video_->setPaused(suspended);
}

void gamegui::BackgroundImageHelper::render(rend::RenderView* renderView, float width, float height) {
	if (!this->fullscreenPass_.isValid())
		return;

	const rend::Texture2D* picture = nullptr;
	float pictureWidth = 1.0f;
	float pictureHeight = 1.0f;

	if (this->video_ && this->customTexture_) {
		(void)this->video_->uploadTo(this->customTexture_);
		picture = this->customTexture_.get();
		pictureWidth = static_cast<float>(this->video_->getWidth());
		pictureHeight = static_cast<float>(this->video_->getHeight());
	} else if (this->customTexture_) {
		picture = this->customTexture_.get();
		pictureWidth = static_cast<float>(this->customTexture_->getWidth());
		pictureHeight = static_cast<float>(this->customTexture_->getHeight());
	} else if (this->gameTexture_ && this->gameTexture_->getTexture()) {
		picture = this->gameTexture_->getTexture().get();
		pictureWidth = static_cast<float>(this->gameTexture_->getWidth());
		pictureHeight = static_cast<float>(this->gameTexture_->getHeight());
	}

	ConstantBufferData cbData{};
	cbData.screenResolution[0] = width;
	cbData.screenResolution[1] = height;
	cbData.imageResolution[0] = pictureWidth;
	cbData.imageResolution[1] = pictureHeight;
	cbData.fit = static_cast<float>(this->settings_.fit);
	cbData.dim = this->settings_.dim;
	cbData.hasImage = picture ? 1.0f : 0.0f;
	cbData.barColor[0] = this->settings_.color[0];
	cbData.barColor[1] = this->settings_.color[1];
	cbData.barColor[2] = this->settings_.color[2];
	cbData.barColor[3] = 1.0f;

	rend::FullscreenDrawParams params;
	params.target = renderView;
	params.viewport = rend::Viewport::fromSize(width, height);
	params.constants = &cbData;
	params.shaderResourceViews = { picture ? picture : this->blankTexture_.get() };
	params.samplerStates = { this->samplerState_.get() };

	this->fullscreenPass_.draw(params);
}
