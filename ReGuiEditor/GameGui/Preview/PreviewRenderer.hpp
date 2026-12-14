#pragma once
#include "MeshLibrary.hpp"
#include "PreviewScene.hpp"

#include <Render/FullscreenPass.hpp>
#include <Render/ResourceManager.hpp>

#include <vector>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	// The simple 3D of the previews, on the GPU: boxes and the models of parts with flat light, seen from a fixed corner with no perspective.
	// The scene is made to fill the target.
	class PreviewRenderer final {
		struct FrameConstants {
			float viewProjection[16] = {};
			float lightDirection[4] = {};
		};

		struct DrawConstants {
			float model[16] = {};
			float color[4] = {};
			float settings[4] = {};
		};

		rend::ResourceManager& resources_;
		MeshLibrary meshes_;

		bool isReady_ = false;
		rend::VertexShaderHandle vertexShader_;
		rend::PixelShaderHandle pixelShader_;
		rend::InputLayoutHandle inputLayout_;
		rend::ConstantBufferHandle frameConstants_;
		rend::ConstantBufferHandle drawConstants_;
		rend::RasterizerStateHandle rasterizerState_;
		rend::DepthStencilStateHandle depthState_;
		rend::BlendStateHandle blendState_;
		rend::SamplerStateHandle samplerState_;
		rend::PipelineContextHandle context_;

		// The box that is drawn for a shape that has no model.
		rend::VertexBufferHandle boxVertices_;
		rend::IndexBufferHandle boxIndices_;

		rend::Texture2DHandle depthTexture_;
		rend::DepthViewHandle depthView_;

		// The scene is drawn here first, and smoothed by the FXAA onto the target.
		rend::Texture2DHandle sceneTexture_;
		rend::RenderViewHandle sceneView_;
		rend::FullscreenPass antialiasPass_;
		rend::SamplerStateHandle antialiasSampler_;

		[[nodiscard]] bool initialise();
		[[nodiscard]] bool ensureDepth(uint32_t width, uint32_t height);
		[[nodiscard]] bool ensureScene(uint32_t width, uint32_t height);
	public:
		PreviewRenderer(rend::ResourceManager& resources, platform::FileSystem& fileSystem) : resources_(resources), meshes_(resources, fileSystem) {}

		// Draws the scene on the target, which was made to be drawn to. False if nothing was drawn.
		[[nodiscard]] bool render(const std::vector<SceneBox>& boxes, rend::Texture2D* target);
	};
}
