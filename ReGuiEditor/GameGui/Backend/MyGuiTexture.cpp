#include "MyGuiTexture.hpp"

#include "MyGuiRenderManager.hpp"
#include "MyGuiRenderTexture.hpp"
#include "MyGuiTextureCacheEntry.hpp"

#include <Base/FileSystem/IFileSystem.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/Cache/CacheStore.hpp>

#include <Render/Common/Format.hpp>
#include <Render/ResourceManager.hpp>
#include <Render/Resources/Texture2D.hpp>

#include <FreeImage/FreeImage.h>

#include <MyGui/MyGUI_DataManager.h>
#include <MyGui/MyGUI_IRenderTarget.h>
#include <MyGui/MyGUI_RenderFormat.h>

#include <Windows.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

gamegui::MyGuiTexture::MyGuiTexture(const std::string& name, MyGuiRenderManager& renderManager) : renderManager_(renderManager), name_(name) {}

gamegui::MyGuiTexture::~MyGuiTexture() {
	this->destroy();
}

bool gamegui::MyGuiTexture::createBacking(int width, int height, rend::Texture2DFlags flags, rend::Format format) {
	this->destroy();

	this->texture_ = this->renderManager_.getRenderer().getResourceManager().createTexture2D(static_cast<uint32_t>(width), static_cast<uint32_t>(height), format, flags);
	if (!this->texture_) {
		LOG_ERROR(CATEGORY_GUI, "Failed to create the {}x{} texture '{}'.", width, height, this->name_);
		return false;
	}

	this->texture_->setDebugName("MyGUI::Texture \"" + this->name_ + "\"");

	this->width_ = width;
	this->height_ = height;
	return true;
}

bool gamegui::MyGuiTexture::upload(const uint8_t* pixels, size_t size) {
	if (!this->texture_ || !pixels)
		return false;

	const uint32_t bytesPerPixel = this->format_ == MyGUI::PixelFormat::L8 ? 1 : BYTES_PER_PIXEL;
	return this->texture_->writeDataRegion(pixels, size, 0, 0, static_cast<uint32_t>(this->width_), static_cast<uint32_t>(this->height_), static_cast<uint32_t>(this->width_) * bytesPerPixel);
}

base::CacheKey gamegui::MyGuiTexture::getCacheKey(const std::string& filename) {
	return { "Textures", filename, TEXTURE_CACHE_VERSION };
}

bool gamegui::MyGuiTexture::loadCache(const std::string& filename) {
	// The key is the file that was found, not its name: the skins of every resolution name the same pictures, in folders of their own.
	const std::string sourcePath = MyGUI::DataManager::getInstance().getDataPath(filename);
	TextureCacheEntry entry;
	if (sourcePath.empty())
		return false;

	// A picture that threads got ready (see warmTexture) comes without reading and unpacking its cache file.
	if (!this->renderManager_.takeWarmed(sourcePath, entry) && !this->renderManager_.getCache().load(getCacheKey(sourcePath), entry))
		return false;

	const uint64_t expectedSize = static_cast<uint64_t>(entry.width) * entry.height * BYTES_PER_PIXEL;
	if (entry.width == 0 || entry.height == 0 || entry.pixels.size() != expectedSize) {
		LOG_WARNING(CATEGORY_GUI, "Texture cache of '{}' is invalid.", filename);
		return false;
	}

	if (!this->createBacking(static_cast<int>(entry.width), static_cast<int>(entry.height), rend::Texture2DFlags::ShaderResource, rend::Format::RGBA8_UNORM))
		return false;

	if (!this->upload(entry.pixels.data(), entry.pixels.size())) {
		LOG_ERROR(CATEGORY_GUI, "Failed to upload the cached texture '{}'.", filename);
		this->destroy();
		return false;
	}

	return true;
}

bool gamegui::MyGuiTexture::storeCache(const std::string& filename, const uint8_t* pixels) {
	if (!this->texture_ || !pixels)
		return false;

	const std::string sourcePath = MyGUI::DataManager::getInstance().getDataPath(filename);
	if (sourcePath.empty())
		return false;

	const uint32_t width = static_cast<uint32_t>(this->width_);
	const uint32_t height = static_cast<uint32_t>(this->height_);
	if (width > MAX_CACHED_TEXTURE_SIZE || height > MAX_CACHED_TEXTURE_SIZE) {
		LOG_WARNING(CATEGORY_GUI, "Texture '{}' is too large to cache.", filename);
		return false;
	}

	TextureCacheEntry entry;
	entry.width = width;
	entry.height = height;
	entry.pixels.assign(pixels, pixels + static_cast<size_t>(width) * height * BYTES_PER_PIXEL);

	const std::filesystem::path dependencies[] = { sourcePath };
	return this->renderManager_.getCache().store(getCacheKey(sourcePath), dependencies, entry);
}

void gamegui::MyGuiTexture::createManual(int width, int height, MyGUI::TextureUsage usage, MyGUI::PixelFormat format) {
	const bool isRenderTarget = usage.isValue(MyGUI::TextureUsage::RenderTarget);
	const bool isSupportedFormat = format == MyGUI::PixelFormat::R8G8B8A8 || (format == MyGUI::PixelFormat::L8 && !isRenderTarget);
	if (!isSupportedFormat || width <= 0 || height <= 0) {
		LOG_ERROR(CATEGORY_GUI, "Unsupported format or invalid size ({}x{}) for the texture '{}'.", width, height, this->name_);
		return;
	}

	rend::Texture2DFlags flags = rend::Texture2DFlags::ShaderResource;
	if (isRenderTarget)
		flags = flags | rend::Texture2DFlags::RenderTarget;

	const rend::Format backingFormat = format == MyGUI::PixelFormat::L8 ? rend::Format::R8_UNORM : rend::Format::RGBA8_UNORM;
	if (this->createBacking(width, height, flags, backingFormat)) {
		this->usage_ = usage;
		this->format_ = format;
	}
}

bool gamegui::MyGuiTexture::decodeFile(const std::vector<uint8_t>& fileData, int& width, int& height, std::vector<uint8_t>& pixels) {
	FIMEMORY* memory = FreeImage_OpenMemory(const_cast<BYTE*>(fileData.data()), static_cast<DWORD>(fileData.size()));
	if (!memory)
		return false;

	const FREE_IMAGE_FORMAT imageFormat = FreeImage_GetFileTypeFromMemory(memory, 0);
	FIBITMAP* bitmap = imageFormat != FIF_UNKNOWN ? FreeImage_LoadFromMemory(imageFormat, memory) : nullptr;
	FreeImage_CloseMemory(memory);

	if (bitmap && (FreeImage_GetImageType(bitmap) != FIT_BITMAP || FreeImage_GetBPP(bitmap) != 32)) {
		FIBITMAP* converted = FreeImage_ConvertTo32Bits(bitmap);
		FreeImage_Unload(bitmap);

		bitmap = converted;
	}

	if (!bitmap || !FreeImage_FlipVertical(bitmap)) {
		if (bitmap)
			FreeImage_Unload(bitmap);

		return false;
	}

	width = static_cast<int>(FreeImage_GetWidth(bitmap));
	height = static_cast<int>(FreeImage_GetHeight(bitmap));
	const size_t byteCount = static_cast<size_t>(width) * height * BYTES_PER_PIXEL;

	pixels.assign(FreeImage_GetBits(bitmap), FreeImage_GetBits(bitmap) + byteCount);
	FreeImage_Unload(bitmap);

	for (size_t index = 0; index < byteCount; index += BYTES_PER_PIXEL)
		std::swap(pixels[index], pixels[index + 2]);

	return true;
}

bool gamegui::MyGuiTexture::prepare(base::ICache& cache, base::IFileSystem& fileSystem, const std::string& sourcePath, TextureCacheEntry& entry) {
	if (cache.load(getCacheKey(sourcePath), entry))
		return true;

	std::vector<uint8_t> fileData;
	int width = 0;
	int height = 0;
	if (!fileSystem.readFile(sourcePath, fileData) || !decodeFile(fileData, width, height, entry.pixels))
		return false;

	if (static_cast<uint32_t>(width) > MAX_CACHED_TEXTURE_SIZE || static_cast<uint32_t>(height) > MAX_CACHED_TEXTURE_SIZE)
		return false;

	entry.width = static_cast<uint32_t>(width);
	entry.height = static_cast<uint32_t>(height);

	const std::filesystem::path dependencies[] = { sourcePath };
	return cache.store(getCacheKey(sourcePath), dependencies, entry);
}

void gamegui::MyGuiTexture::loadFromFile(const std::string& filename) {
	if (this->loadCache(filename))
		return;

	LOG_INFO(CATEGORY_GUI, "Texture cache miss: {}", filename);

	const std::string path = MyGUI::DataManager::getInstance().getDataPath(filename);
	std::vector<uint8_t> fileData;
	if (path.empty() || !this->renderManager_.getFileSystem().readFile(path, fileData)) {
		LOG_ERROR(CATEGORY_GUI, "Failed to read the texture file '{}'.", filename);
		return;
	}

	int width = 0;
	int height = 0;
	std::vector<uint8_t> pixels;
	if (!decodeFile(fileData, width, height, pixels)) {
		LOG_ERROR(CATEGORY_GUI, "Failed to decode the image '{}'.", filename);
		return;
	}

	if (!this->createBacking(width, height, rend::Texture2DFlags::ShaderResource, rend::Format::RGBA8_UNORM) || !this->upload(pixels.data(), pixels.size())) {
		LOG_ERROR(CATEGORY_GUI, "Failed to upload the texture '{}'.", filename);

		this->destroy();
		return;
	}

	(void)this->storeCache(filename, pixels.data());
}

void gamegui::MyGuiTexture::saveToFile(const std::string& filename) {
	LOG_WARNING(CATEGORY_GUI, "Saving textures is not supported (requested '{}').", filename);
}

void gamegui::MyGuiTexture::destroy() {
	this->renderTarget_.reset();
	this->texture_.reset();

	this->pixels_.clear();
	this->pixels_.shrink_to_fit();

	this->width_ = 0;
	this->height_ = 0;
	this->isLocked_ = false;
	this->usage_ = MyGUI::TextureUsage::Default;
	this->format_ = MyGUI::PixelFormat::R8G8B8A8;
}

void* gamegui::MyGuiTexture::lock(MyGUI::TextureUsage access) {
	if (this->isLocked_ || !this->texture_)
		return nullptr;

	if (!access.isValue(MyGUI::TextureUsage::Write)) {
		LOG_ERROR(CATEGORY_GUI, "Only write access is supported for locking textures.");
		return nullptr;
	}

	this->isLocked_ = true;
	this->pixels_.assign(static_cast<size_t>(this->width_) * this->height_ * this->getNumElemBytes(), 0);
	return this->pixels_.data();
}

void gamegui::MyGuiTexture::unlock() {
	if (!this->isLocked_)
		return;

	if (!this->upload(this->pixels_.data(), this->pixels_.size()))
		LOG_ERROR(CATEGORY_GUI, "Failed to upload the texture '{}'.", this->name_);

	this->pixels_.clear();
	this->pixels_.shrink_to_fit();
	this->isLocked_ = false;
}

MyGUI::IRenderTarget* gamegui::MyGuiTexture::getRenderTarget() {
	if (!this->texture_ || !(this->texture_->getFlags() & rend::Texture2DFlags::RenderTarget))
		return nullptr;

	if (!this->renderTarget_)
		this->renderTarget_ = std::make_unique<MyGuiRenderTexture>(this, this->renderManager_);

	return this->renderTarget_.get();
}
