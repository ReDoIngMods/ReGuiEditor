#pragma once
#include <MyGui/MyGUI_IRenderTarget.h>
#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_RenderFormat.h>

#include <Base/Cache/ICache.hpp>

#include <Render/Common/Format.hpp>
#include <Render/Resources/Texture2D.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace base {
	class IFileSystem;
}

namespace gamegui {
	struct TextureCacheEntry;
	class MyGuiRenderManager;
	class MyGuiRenderTexture;

	class MyGuiTexture : public MyGUI::ITexture {
		friend MyGuiRenderTexture;

		static constexpr uint32_t BYTES_PER_PIXEL = 4;
		static constexpr uint32_t MAX_CACHED_TEXTURE_SIZE = 8192;
		static constexpr uint32_t TEXTURE_CACHE_VERSION = 8;

		MyGuiRenderManager& renderManager_;

		rend::Texture2DHandle texture_;
		std::unique_ptr<MyGuiRenderTexture> renderTarget_;

		std::vector<uint8_t> pixels_;
		bool isLocked_ = false;

		int width_ = 0;
		int height_ = 0;

		MyGUI::PixelFormat format_ = MyGUI::PixelFormat::R8G8B8A8;
		MyGUI::TextureUsage usage_ = MyGUI::TextureUsage::Default;
		std::string name_;
		std::string shaderName_;

		bool loadCache(const std::string& filename);
		bool storeCache(const std::string& filename, const uint8_t* pixels);

		bool createBacking(int width, int height, rend::Texture2DFlags flags, rend::Format format);
		bool upload(const uint8_t* pixels, size_t size);
	public:
		MyGuiTexture(const std::string& name, MyGuiRenderManager& renderManager);
		~MyGuiTexture() override;

		[[nodiscard]] static base::CacheKey getCacheKey(const std::string& filename);

		// Decodes an image file into RGBA8 pixels, the top row last (the layout the textures are uploaded in).
		[[nodiscard]] static bool decodeFile(const std::vector<uint8_t>& fileData, int& width, int& height, std::vector<uint8_t>& pixels);

		// Reads the texture of an image file from the cache, or decodes it and puts it there, without a GPU. Safe to call from another thread.
		// `sourcePath` is the file the texture is loaded from (what the data manager found), not the name MyGUI asks for.
		static bool prepare(base::ICache& cache, base::IFileSystem& fileSystem, const std::string& sourcePath, TextureCacheEntry& entry);

		const std::string& getName() const override { return this->name_; }

		void createManual(int width, int height, MyGUI::TextureUsage usage, MyGUI::PixelFormat format) override;
		void loadFromFile(const std::string& filename) override;
		void saveToFile(const std::string& filename) override;
		void destroy() override;
		void setShader(const std::string& shaderName) override { this->shaderName_ = shaderName; }

		void* lock(MyGUI::TextureUsage access) override;
		void unlock() override;
		bool isLocked() const override { return this->isLocked_; }

		int getWidth() const override { return this->width_; }
		int getHeight() const override { return this->height_; }

		MyGUI::PixelFormat getFormat() const override { return this->format_; }
		MyGUI::TextureUsage getUsage() const override { return this->usage_; }
		size_t getNumElemBytes() const override { return this->format_ == MyGUI::PixelFormat::L8 ? 1 : 4; }

		MyGUI::IRenderTarget* getRenderTarget() override;

		rend::Texture2DHandle getTexture() const { return this->texture_; }
		const std::string& getShaderName() const { return this->shaderName_; }
	};
}
