#pragma once
#include "ResourceManager.hpp"

#include "Common/Viewport.hpp"

#include "Resources/BlendState.hpp"
#include "Resources/PipelineContext.hpp"
#include "Resources/RenderView.hpp"
#include "Resources/SamplerState.hpp"
#include "Resources/ShaderResourceView.hpp"

#include "Resources/Buffers/ConstantBuffer.hpp"

#include "Resources/Shaders/PixelShader.hpp"
#include "Resources/Shaders/VertexShader.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace rend {
	struct FullscreenPassDesc {
		std::string pixelShader;
		std::string pixelEntrypoint = "psMain";
		std::vector<std::string> macros;

		std::string vertexShader = "$RGE_DATA/Shaders/gui_fullscreen_triangle.hlsl";
		std::string vertexEntrypoint = "vsMain";

		uint32_t constantBufferSize = 0;

		std::string debugName;
	};

	struct FullscreenDrawParams {
		rend::RenderView* target = nullptr;

		rend::Viewport viewport;

		const void* constants = nullptr;

		std::vector<const rend::ShaderResourceView*> shaderResourceViews;
		std::vector<const rend::SamplerState*> samplerStates;

		std::vector<const rend::ConstantBuffer*> extraConstantBuffers;

		const rend::BlendState* blendState = nullptr;
	};

	// Draws one oversized triangle covering the viewport with a user pixel shader. Every pass owns its PipelineContext, so draw() is safe inside another active context (e.g. a callback that is already drawing).
	class FullscreenPass {
		rend::VertexShaderHandle vertexShader_;
		rend::PixelShaderHandle pixelShader_;
		rend::ConstantBufferHandle constantBuffer_;
		rend::PipelineContextHandle pipelineContext_;

		uint32_t constantBufferSize_ = 0;
	public:
		FullscreenPass() = default;
		~FullscreenPass() { this->cleanup(); }

		FullscreenPass(const FullscreenPass&) = delete;
		FullscreenPass& operator=(const FullscreenPass&) = delete;

		[[nodiscard]] bool init(rend::ResourceManager& resourceManager, const rend::FullscreenPassDesc& desc);
		void cleanup();

		[[nodiscard]] bool isValid() const { return this->pipelineContext_ && this->pixelShader_ && this->vertexShader_; }

		bool draw(const rend::FullscreenDrawParams& params);
	};
}