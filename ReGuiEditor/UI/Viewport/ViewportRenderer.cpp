#include "ViewportRenderer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Render/Common/Viewport.hpp>
#include <Render/Resources/SwapChain.hpp>

#include <algorithm>

bool ui::ViewportRenderer::initialize(rend::ResourceManager& resourceManager) {
	bool isOk = true;

	const auto initPass = [&](rend::FullscreenPass& pass, const char* shader, uint32_t constantsSize, const char* name) -> void {
		rend::FullscreenPassDesc desc;
		desc.pixelShader = shader;
		desc.constantBufferSize = constantsSize;
		desc.debugName = name;

		if (!pass.init(resourceManager, desc)) {
			LOG_ERROR(CATEGORY_UI, "Failed to create the viewport pass '{}'.", name);
			isOk = false;
		}
	};

	initPass(this->gridPass_, "$RGE_DATA/Shaders/gui_grid.hlsl", sizeof(GridConstants), "Viewport::Grid");
	initPass(this->canvasPass_, "$RGE_DATA/Shaders/viewport_canvas.hlsl", sizeof(CanvasConstants), "Viewport::Canvas");
	initPass(this->snapGridPass_, "$RGE_DATA/Shaders/viewport_snap_grid.hlsl", sizeof(SnapGridConstants), "Viewport::SnapGrid");
	initPass(this->gizmoPass_, "$RGE_DATA/Shaders/viewport_gizmo.hlsl", sizeof(GizmoConstants), "Viewport::Gizmo");

	this->sampler_ = resourceManager.createLinearSamplerState(rend::SamplerAddressMode::Clamp);
	this->blendState_ = resourceManager.createDefaultBlendState();
	if (!this->sampler_ || !this->blendState_) {
		LOG_ERROR(CATEGORY_UI, "Failed to create the viewport sampler or blend state.");
		isOk = false;
	}

	return isOk;
}

void ui::ViewportRenderer::render(rend::SwapChain& swapChain, const ViewState& state) {
	const rend::RefCountPtr<rend::RenderView> target = swapChain.getRenderTargetView();
	if (!target || !this->blendState_ || !this->sampler_)
		return;

	const rend::RefCountPtr<rend::Texture2D> texture = target->getTexture();
	if (!texture)
		return;

	rend::Viewport viewport = rend::Viewport::fromSize(static_cast<float>(texture->getWidth()), static_cast<float>(texture->getHeight()));

	const float zoomPhysical = state.zoom * state.dpr;

	if (state.showGrid) {
		GridConstants constants;
		constants.pan[0] = static_cast<float>(state.pan.x()) * zoomPhysical;
		constants.pan[1] = static_cast<float>(state.pan.y()) * zoomPhysical;
		constants.cellSize = GRID_BASE_SIZE * zoomPhysical;

		rend::FullscreenDrawParams params;
		params.target = target.get();
		params.viewport = viewport;
		params.constants = &constants;

		(void)this->gridPass_.draw(params);
	}

	if (state.gameGuiView && state.canvasSize.width() > 0.0 && state.canvasSize.height() > 0.0) {
		CanvasConstants constants;
		constants.pan[0] = static_cast<float>(state.pan.x());
		constants.pan[1] = static_cast<float>(state.pan.y());
		constants.canvasSize[0] = static_cast<float>(state.canvasSize.width());
		constants.canvasSize[1] = static_cast<float>(state.canvasSize.height());
		constants.zoom = state.zoom;
		constants.dpr = state.dpr;

		rend::FullscreenDrawParams params;
		params.target = target.get();
		params.viewport = viewport;
		params.constants = &constants;
		params.shaderResourceViews = { state.gameGuiView };
		params.samplerStates = { this->sampler_.get() };
		params.blendState = this->blendState_.get();

		(void)this->canvasPass_.draw(params);
	}

	const float snapSpacing = static_cast<float>(std::min(state.snapGrid.cell.width(), state.snapGrid.cell.height()));
	if (snapSpacing * zoomPhysical >= MIN_SNAP_LINE_SPACING && state.canvasSize.width() > 0.0 && state.canvasSize.height() > 0.0) {
		SnapGridConstants constants;
		constants.pan[0] = static_cast<float>(state.pan.x());
		constants.pan[1] = static_cast<float>(state.pan.y());
		constants.canvasSize[0] = static_cast<float>(state.canvasSize.width());
		constants.canvasSize[1] = static_cast<float>(state.canvasSize.height());
		constants.zoom = state.zoom;
		constants.dpr = state.dpr;
		constants.origin[0] = static_cast<float>(state.snapGrid.origin.x());
		constants.origin[1] = static_cast<float>(state.snapGrid.origin.y());
		constants.cellSize[0] = static_cast<float>(state.snapGrid.cell.width());
		constants.cellSize[1] = static_cast<float>(state.snapGrid.cell.height());

		rend::FullscreenDrawParams params;
		params.target = target.get();
		params.viewport = viewport;
		params.constants = &constants;
		params.blendState = this->blendState_.get();

		(void)this->snapGridPass_.draw(params);
	}

	const auto drawOutline = [&](const QRectF& rect, bool hasHandles) -> void {
		GizmoConstants constants;
		constants.rect[0] = static_cast<float>(rect.left()) * state.dpr;
		constants.rect[1] = static_cast<float>(rect.top()) * state.dpr;
		constants.rect[2] = static_cast<float>(rect.right()) * state.dpr;
		constants.rect[3] = static_cast<float>(rect.bottom()) * state.dpr;
		constants.handleHalfSize = hasHandles ? HANDLE_SIZE * 0.5f * state.dpr : 0.0f;
		constants.outlineThickness = OUTLINE_THICKNESS * state.dpr;
		constants.handleBorderThickness = HANDLE_BORDER_THICKNESS * state.dpr;

		rend::FullscreenDrawParams params;
		params.target = target.get();
		params.viewport = viewport;
		params.constants = &constants;
		params.blendState = this->blendState_.get();

		(void)this->gizmoPass_.draw(params);
	};

	for (const QRectF& rect : state.memberRects)
		drawOutline(rect, false);

	if (state.gizmoRect)
		drawOutline(*state.gizmoRect, true);
}
