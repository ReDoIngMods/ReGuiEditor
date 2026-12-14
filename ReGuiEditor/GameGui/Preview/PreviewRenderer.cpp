#include "PreviewRenderer.hpp"

#include <GameGui/Backend/SceneChanges.hpp>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <numbers>

constexpr const char* SHADER_FILE = "$RGE_DATA/Shaders/preview_mesh.hlsl";
constexpr const char* ANTIALIAS_SHADER_FILE = "$RGE_DATA/Shaders/preview_fxaa.hlsl";

constexpr float YAW_DEGREES = 40.0f;
constexpr float PITCH_DEGREES = 28.0f;
constexpr float MARGIN = 0.08f;

// Where the light comes from, toward the scene; z is up.
constexpr std::array<float, 3> LIGHT = { 0.35f, -0.45f, 0.82f };

using Vec = std::array<float, 3>;

[[nodiscard]] static float dot(const Vec& first, const Vec& second) {
	return first[0] * second[0] + first[1] * second[1] + first[2] * second[2];
}

bool gamegui::PreviewRenderer::initialise() {
	this->vertexShader_ = this->resources_.createShader<rend::VertexShader>(SHADER_FILE, "vsMain");
	this->pixelShader_ = this->resources_.createShader<rend::PixelShader>(SHADER_FILE, "psMain");
	if (!this->vertexShader_ || !this->pixelShader_)
		return false;

	rend::InputLayoutDesc layout;
	layout.addElement("POSITION", 0, rend::Format::RGB32_FLOAT);
	layout.addElement("NORMAL", 0, rend::Format::RGB32_FLOAT);
	layout.addElement("TEXCOORD", 0, rend::Format::RG32_FLOAT);
	this->inputLayout_ = this->resources_.createInputLayout(layout, this->vertexShader_);

	this->frameConstants_ = this->resources_.createConstantBuffer(sizeof(FrameConstants));
	this->drawConstants_ = this->resources_.createConstantBuffer(sizeof(DrawConstants));

	rend::RasterizerDesc rasterizer;
	rasterizer.cullMode = rend::CullingMode::None;
	this->rasterizerState_ = this->resources_.createRasterizerState(rasterizer);

	rend::DepthStencilDesc depth;
	depth.depthEnable = true;
	depth.depthWriteMask = true;
	depth.depthFunc = rend::ComparisonFunction::Less;
	this->depthState_ = this->resources_.createDepthStencilState(depth);

	this->blendState_ = this->resources_.createDefaultBlendState();
	this->samplerState_ = this->resources_.createLinearSamplerState(rend::SamplerAddressMode::Wrap);
	this->context_ = this->resources_.createPipelineContext("Preview");

	rend::FullscreenPassDesc antialias;
	antialias.pixelShader = ANTIALIAS_SHADER_FILE;
	antialias.constantBufferSize = sizeof(float) * 4;
	antialias.debugName = "Preview FXAA";
	if (!this->antialiasPass_.init(this->resources_, antialias))
		return false;

	this->antialiasSampler_ = this->resources_.createLinearSamplerState(rend::SamplerAddressMode::Clamp);

	// A box of one unit with its middle at the origin: four vertices for each of its six sides, so that every side has its own normal.
	std::vector<MeshVertex> vertices;
	std::vector<uint32_t> indices;
	for (size_t axis = 0; axis < 3; ++axis) {
		for (const float sign : { -1.0f, 1.0f }) {
			const size_t first = (axis + 1) % 3;
			const size_t second = (axis + 2) % 3;
			const uint32_t start = static_cast<uint32_t>(vertices.size());

			const float signs[4][2] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
			for (const auto& corner : signs) {
				MeshVertex vertex;
				vertex.position[axis] = sign * 0.5f;
				vertex.position[first] = corner[0] * 0.5f;
				vertex.position[second] = corner[1] * 0.5f;
				vertex.normal = { 0.0f, 0.0f, 0.0f };
				vertex.normal[axis] = sign;
				vertices.push_back(vertex);
			}

			for (const uint32_t index : { 0u, 1u, 2u, 0u, 2u, 3u })
				indices.push_back(start + index);
		}
	}

	this->boxVertices_ = this->resources_.createVertexBuffer(static_cast<uint32_t>(sizeof(MeshVertex)), static_cast<uint32_t>(vertices.size()), vertices.data());
	this->boxIndices_ = this->resources_.createIndexBuffer(rend::IndexBufferFormat::UInt32, static_cast<uint32_t>(indices.size()), indices.data());

	return this->inputLayout_ && this->frameConstants_ && this->drawConstants_ && this->rasterizerState_ && this->depthState_ && this->blendState_
		&& this->samplerState_ && this->context_ && this->antialiasSampler_ && this->boxVertices_ && this->boxIndices_;
}

bool gamegui::PreviewRenderer::ensureDepth(uint32_t width, uint32_t height) {
	if (this->depthTexture_ && this->depthTexture_->getWidth() == width && this->depthTexture_->getHeight() == height)
		return true;

	this->depthView_.reset();
	this->depthTexture_ = this->resources_.createTexture2D(width, height, rend::Format::D32_FLOAT, rend::Texture2DFlags::DepthStencil);
	if (this->depthTexture_)
		this->depthView_ = this->resources_.createDepthView(this->depthTexture_);

	return this->depthView_ != nullptr;
}

bool gamegui::PreviewRenderer::ensureScene(uint32_t width, uint32_t height) {
	if (this->sceneTexture_ && this->sceneTexture_->getWidth() == width && this->sceneTexture_->getHeight() == height)
		return true;

	this->sceneView_.reset();
	this->sceneTexture_ = this->resources_.createTexture2D(width, height, rend::Format::RGBA8_UNORM, rend::Texture2DFlags::ShaderResource | rend::Texture2DFlags::RenderTarget);
	if (this->sceneTexture_)
		this->sceneView_ = this->resources_.createRenderView(this->sceneTexture_);

	return this->sceneView_ != nullptr;
}

bool gamegui::PreviewRenderer::render(const std::vector<SceneBox>& boxes, rend::Texture2D* target) {
	SceneChanges::mark();
	if (boxes.empty() || !target)
		return false;

	if (!this->isReady_) {
		this->isReady_ = this->initialise();
		if (!this->isReady_) {
			LOG_ERROR(CATEGORY_GUI, "The preview renderer could not be set up.");
			return false;
		}
	}

	const uint32_t width = target->getWidth();
	const uint32_t height = target->getHeight();
	if (!this->ensureDepth(width, height) || !this->ensureScene(width, height))
		return false;

	rend::RenderViewHandle targetView = this->resources_.createRenderView(target);
	if (!targetView)
		return false;

	// What is drawn: for every shape its model, or the box, and where it is.
	struct Item {
		std::shared_ptr<const GpuMesh> mesh;
		rend::Texture2DHandle blockTexture; // The picture of a block, along the grid
		rend::Texture2DHandle blockNormals;
		DrawConstants constants;
	};

	std::vector<Item> items;
	items.reserve(boxes.size());

	// The camera: right, up and forward, found from the turn about z and the pitch down.
	const float yaw = YAW_DEGREES * std::numbers::pi_v<float> / 180.0f;
	const float pitch = PITCH_DEGREES * std::numbers::pi_v<float> / 180.0f;
	const Vec right = { std::cos(yaw), std::sin(yaw), 0.0f };
	const Vec horizontal = { -std::sin(yaw), std::cos(yaw), 0.0f };
	const Vec forward = { horizontal[0] * std::cos(pitch), horizontal[1] * std::cos(pitch), -std::sin(pitch) };
	const Vec up = { horizontal[0] * std::sin(pitch), horizontal[1] * std::sin(pitch), std::cos(pitch) };

	constexpr float HIGHEST = std::numeric_limits<float>::max();
	std::array<float, 3> low = { HIGHEST, HIGHEST, HIGHEST };   // In the view: across, up, forward
	std::array<float, 3> high = { -HIGHEST, -HIGHEST, -HIGHEST };

	for (const SceneBox& box : boxes) {
		Item item;
		item.mesh = this->meshes_.find(box.renderable);
		if (!item.mesh && !box.texture.empty()) {
			item.blockTexture = this->meshes_.loadTexture(box.texture);
			item.constants.settings[1] = box.tiling;

			if (!box.normalMap.empty())
				item.blockNormals = this->meshes_.loadTexture(box.normalMap);
		}

		// The model has the sizes of the world; a box has its own.
		DrawConstants& constants = item.constants;
		Vec boundsLow = { -0.5f, -0.5f, -0.5f };
		Vec boundsHigh = { 0.5f, 0.5f, 0.5f };
		Vec scale = box.size;
		if (item.mesh) {
			boundsLow = item.mesh->boundsMin;
			boundsHigh = item.mesh->boundsMax;
			scale = { 1.0f, 1.0f, 1.0f }; // The models are in cells, like the scene
		}

		// The matrix takes a row of a point: the first three rows are the axes, the last is where the shape is.
		for (size_t row = 0; row < 3; ++row) {
			for (size_t column = 0; column < 3; ++column)
				constants.model[row * 4 + column] = box.axes[row][column] * scale[row];

			constants.model[row * 4 + 3] = 0.0f;
		}

		for (size_t column = 0; column < 3; ++column)
			constants.model[12 + column] = box.center[column];

		constants.model[15] = 1.0f;

		constants.color[0] = box.color[0];
		constants.color[1] = box.color[1];
		constants.color[2] = box.color[2];
		constants.color[3] = 1.0f;

		for (int mask = 0; mask < 8; ++mask) {
			Vec local;
			for (size_t axis = 0; axis < 3; ++axis)
				local[axis] = ((mask >> axis) & 1) != 0 ? boundsHigh[axis] : boundsLow[axis];

			Vec point = box.center;
			for (size_t row = 0; row < 3; ++row) {
				for (size_t component = 0; component < 3; ++component)
					point[component] += box.axes[row][component] * scale[row] * local[row];
			}

			const std::array<float, 3> view = { dot(point, right), dot(point, up), dot(point, forward) };
			for (size_t axis = 0; axis < 3; ++axis) {
				low[axis] = std::min(low[axis], view[axis]);
				high[axis] = std::max(high[axis], view[axis]);
			}
		}

		items.push_back(std::move(item));
	}

	// The scene is made to fill the picture.
	const float sceneWidth = std::max(high[0] - low[0], 0.0001f);
	const float sceneHeight = std::max(high[1] - low[1], 0.0001f);
	const float pixelsPerUnit = std::min(static_cast<float>(width) * (1.0f - 2.0f * MARGIN) / sceneWidth, static_cast<float>(height) * (1.0f - 2.0f * MARGIN) / sceneHeight);
	const float scaleX = pixelsPerUnit * 2.0f / static_cast<float>(width);
	const float scaleY = pixelsPerUnit * 2.0f / static_cast<float>(height);
	const float middleX = (low[0] + high[0]) * 0.5f;
	const float middleY = (low[1] + high[1]) * 0.5f;
	const float depthRange = std::max(high[2] - low[2], 0.0001f) * 1.1f;
	const float depthStart = low[2] - depthRange * 0.05f;

	FrameConstants frame;
	for (size_t row = 0; row < 3; ++row) {
		frame.viewProjection[row * 4 + 0] = right[row] * scaleX;
		frame.viewProjection[row * 4 + 1] = up[row] * scaleY;
		frame.viewProjection[row * 4 + 2] = forward[row] / depthRange;
		frame.viewProjection[row * 4 + 3] = 0.0f;
	}

	frame.viewProjection[12] = -middleX * scaleX;
	frame.viewProjection[13] = -middleY * scaleY;
	frame.viewProjection[14] = -depthStart / depthRange;
	frame.viewProjection[15] = 1.0f;

	const float lightLength = std::sqrt(dot(LIGHT, LIGHT));
	for (size_t axis = 0; axis < 3; ++axis)
		frame.lightDirection[axis] = LIGHT[axis] / lightLength;

	FrameConstants* mappedFrame = nullptr;
	if (!this->frameConstants_->mapBuffer(&mappedFrame, rend::BufferMapType::WriteDiscard))
		return false;

	std::memcpy(mappedFrame, &frame, sizeof(FrameConstants));
	(void)this->frameConstants_->unmapBuffer();

	if (!this->context_->begin())
		return false;

	const float clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	this->context_->setRenderTarget(this->sceneView_, this->depthView_);
	this->context_->clearRenderView(this->sceneView_, clear);
	this->context_->clearDepthView(this->depthView_, 1.0f);

	this->context_->setViewports(rend::Viewport::fromSize(static_cast<float>(width), static_cast<float>(height)));
	this->context_->setRasterizerState(this->rasterizerState_);
	this->context_->setDepthStencilState(this->depthState_);
	this->context_->setBlendState(this->blendState_);
	this->context_->setPrimitiveTopology(rend::PrimitiveTopology::TriangleList);

	this->context_->setInputLayout(this->inputLayout_);
	this->context_->setVertexShader(this->vertexShader_);
	this->context_->setPixelShader(this->pixelShader_);
	this->context_->setConstantBuffers<rend::ShaderStage::Vertex>(0, this->frameConstants_.get(), this->drawConstants_.get());
	this->context_->setConstantBuffers<rend::ShaderStage::Pixel>(0, this->frameConstants_.get(), this->drawConstants_.get());
	this->context_->setSamplerStates<rend::ShaderStage::Pixel>(this->samplerState_);

	for (Item& item : items) {
		const auto drawPart = [&](rend::VertexBuffer* vertices, rend::IndexBuffer* indices, uint32_t indexCount, rend::Texture2D* picture, rend::Texture2D* normals, bool isBlock) -> void {
			// 1 is a picture on the coordinates of the mesh, 2 is one on the grid of the world.
			item.constants.settings[0] = picture ? (isBlock ? 2.0f : 1.0f) : 0.0f;

			// The bumps of a block are in a second picture.
			item.constants.settings[2] = normals ? 1.0f : 0.0f;

			DrawConstants* mapped = nullptr;
			if (!this->drawConstants_->mapBuffer(&mapped, rend::BufferMapType::WriteDiscard))
				return;

			std::memcpy(mapped, &item.constants, sizeof(DrawConstants));
			(void)this->drawConstants_->unmapBuffer();

			if (picture && normals)
				this->context_->setShaderResourceViews<rend::ShaderStage::Pixel>(picture, normals);
			else if (picture)
				this->context_->setShaderResourceViews<rend::ShaderStage::Pixel>(picture);
			else
				this->context_->clearShaderResourceViews<rend::ShaderStage::Pixel>();

			this->context_->setVertexBuffers(vertices);
			this->context_->setIndexBuffer(indices);
			this->context_->drawIndexed(indexCount, 0, 0);
		};

		if (item.mesh) {
			for (const GpuSubMesh& part : item.mesh->subMeshes)
				drawPart(part.vertices.get(), part.indices.get(), part.indexCount, part.diffuse.get(), nullptr, false);
		} else {
			drawPart(this->boxVertices_.get(), this->boxIndices_.get(), 36, item.blockTexture.get(), item.blockNormals.get(), true);
		}
	}

	this->context_->clearRenderViews();
	if (!this->context_->end())
		return false;

	const float constants[4] = { 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height), 0.0f, 0.0f };

	rend::FullscreenDrawParams params;
	params.target = targetView.get();
	params.viewport = rend::Viewport::fromSize(static_cast<float>(width), static_cast<float>(height));
	params.constants = constants;
	params.shaderResourceViews = { this->sceneView_.get() };
	params.samplerStates = { this->antialiasSampler_.get() };

	return this->antialiasPass_.draw(params);
}
