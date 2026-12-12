#pragma once
#include "MyGuiTexture.hpp"
#include "MyGuiVertexBuffer.hpp"

#include <Render/Common/RefCounter.hpp>
#include <Base/Cache/ICache.hpp>
#include <Base/FileSystem/IFileSystem.hpp>
#include <Render/Renderer.hpp>

#include <Render/Resources/BlendState.hpp>
#include <Render/Resources/DepthStencilState.hpp>
#include <Render/Resources/RasterizerState.hpp>
#include <Render/Resources/SamplerState.hpp>

#include <Render/Resources/PipelineContext.hpp>

#include <Render/Resources/RenderView.hpp>

#include <Render/Resources/Shaders/InputLayout.hpp>
#include <Render/Resources/Shaders/PixelShader.hpp>
#include <Render/Resources/Shaders/VertexShader.hpp>

#include <MyGui/MyGUI_IRenderTarget.h>
#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_IVertexBuffer.h>
#include <MyGui/MyGUI_RenderFormat.h>
#include <MyGui/MyGUI_RenderManager.h>
#include <MyGui/MyGUI_RenderTargetInfo.h>
#include <MyGui/MyGUI_Timer.h>
#include <MyGui/MyGUI_Types.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_set>

namespace gamegui {
	class MyGuiRenderManager : public MyGUI::RenderManager, public MyGUI::IRenderTarget {
		rend::Renderer& renderer_;
		base::IFileSystem& fileSystem_;
		base::ICache& cache_;

		rend::RefCountPtr<rend::SamplerState> samplerState_;
		rend::RefCountPtr<rend::BlendState> blendState_;
		rend::RefCountPtr<rend::BlendState> additiveBlendState_;
		std::unordered_set<std::string> additiveTextures_;
		bool isAdditiveBound_ = false;
		rend::RefCountPtr<rend::RasterizerState> rasterizerState_;
		rend::RefCountPtr<rend::DepthStencilState> depthStencilState_;

		rend::RefCountPtr<rend::PipelineContext> pipelineContext_;

		struct Shader {
			rend::RefCountPtr<rend::VertexShader> vertexShader;
			rend::RefCountPtr<rend::PixelShader> pixelShader;
			rend::RefCountPtr<rend::InputLayout> inputLayout;

			bool isValid() const {
				return this->vertexShader && this->pixelShader && this->inputLayout;
			}

			void reset() {
				this->vertexShader.reset();
				this->pixelShader.reset();
				this->inputLayout.reset();
			}
		} shaderPlain, shaderTextured;

		std::map<std::string, MyGuiRenderManager::Shader> registeredShaders_;

		const MyGuiRenderManager::Shader& getTexturedShader(const MyGuiTexture& texture) const;
		[[nodiscard]] static rend::RefCountPtr<rend::InputLayout> createGuiInputLayout(rend::ResourceManager& resourceManager, const rend::RefCountPtr<rend::VertexShader>& vertexShader, bool textured);

		MyGUI::IntSize viewSize = { 0, 0 };
		MyGUI::VertexColourType vertexFormat = MyGUI::VertexColourType::ColourABGR;
		MyGUI::RenderTargetInfo info{};

		std::map<std::string, std::unique_ptr<MyGuiTexture>> textures;

		rend::RefCountPtr<rend::RenderView> renderView_;

		MyGUI::Timer timer_;
		uint32_t lastTime_ = 0;

		bool needsUpdate_ = false;
		bool isActive_ = false;
	public:
		MyGuiRenderManager(rend::Renderer& renderer, base::IFileSystem& fileSystem, base::ICache& cache) : renderer_(renderer), fileSystem_(fileSystem), cache_(cache) {}

		[[nodiscard]] rend::Renderer& getRenderer() const { return this->renderer_; }
		[[nodiscard]] base::IFileSystem& getFileSystem() const { return this->fileSystem_; }
		[[nodiscard]] base::ICache& getCache() const { return this->cache_; }

		bool initialise();
		void shutdown();

		virtual MyGUI::IVertexBuffer* createVertexBuffer() override {
			return new MyGuiVertexBuffer(this->renderer_.getResourceManager());
		}

		virtual void destroyVertexBuffer(MyGUI::IVertexBuffer* _buffer) override {
			delete _buffer;
		}

		virtual MyGUI::ITexture* createTexture(const std::string& _name) override;
		virtual void destroyTexture(MyGUI::ITexture* _texture) override;
		virtual MyGUI::ITexture* getTexture(const std::string& _name) override;

		virtual const MyGUI::IntSize& getViewSize() const override { return this->viewSize; }
		virtual MyGUI::VertexColourType getVertexFormat() const override { return this->vertexFormat; }
		virtual bool isFormatSupported(MyGUI::PixelFormat _format, MyGUI::TextureUsage _usage) override {
			return _format == MyGUI::PixelFormat::R8G8B8A8 || (_format == MyGUI::PixelFormat::L8 && !_usage.isValue(MyGUI::TextureUsage::RenderTarget));
		}

		virtual void begin() override;
		virtual void end() override;

		virtual void doRender(MyGUI::IVertexBuffer* _buffer, MyGUI::ITexture* _texture, size_t _count) override;

		virtual void registerShader(const std::string& _shaderName, const std::string& _vertexProgramFile, const std::string& _fragmentProgramFile) override;
		virtual const MyGUI::RenderTargetInfo& getInfo() const override { return this->info; }

		void setupContext(rend::PipelineContext& context, rend::RenderView* renderView, float width, float height);
		void drawBatch(rend::PipelineContext& context, MyGUI::IVertexBuffer* _buffer, MyGUI::ITexture* _texture, size_t _count);

		// The textures of this name are drawn added to what is behind them instead of over it.
		void markAdditive(const std::string& textureName) { this->additiveTextures_.insert(textureName); }

		void setRenderView(rend::RenderView* renderView) { this->renderView_ = renderView; }

		void drawOneFrame();
		void setViewSize(int _width, int _height) override;

		void destroyAllResources();
	};
}
