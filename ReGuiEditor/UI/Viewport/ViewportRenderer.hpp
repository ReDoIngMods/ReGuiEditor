#pragma once
#include "SelectionGizmo.hpp"

#include <Render/FullscreenPass.hpp>

#include <QtCore/QPointF>
#include <QtCore/QRectF>
#include <QtCore/QSizeF>

#include <optional>
#include <vector>

namespace rend {
	class SwapChain;
}

namespace ui {
	// What the viewport draws in one frame. Positions are in logical pixels; `dpr` converts them to physical pixels.
	struct ViewState {
		QPointF pan = { 0.0, 0.0 };
		float zoom = 1.0f;
		float dpr = 1.0f;

		QSizeF canvasSize = { 0.0, 0.0 };
		const rend::ShaderResourceView* gameGuiView = nullptr;

		std::optional<QRectF> gizmoRect;  // Logical pixels; the box around the selection, with handles
		std::vector<QRectF> memberRects;  // Logical pixels; the outline of each selected widget when there are several
		bool showGrid = true;
		SnapGrid snapGrid;         // Render target pixels; empty cells draw no snap grid.
	};

	// Draws the checker grid, the game GUI on its canvas, the snap grid and the selection gizmo into a swap chain.
	class ViewportRenderer {
		static constexpr float GRID_BASE_SIZE = 45.0f;
		static constexpr float HANDLE_SIZE = 8.0f;
		static constexpr float MIN_SNAP_LINE_SPACING = 4.0f; // Physical pixels; closer lines are not drawn.
		static constexpr float OUTLINE_THICKNESS = 1.5f;
		static constexpr float HANDLE_BORDER_THICKNESS = 1.0f;

		struct alignas(16) GridConstants {
			float origin[2] = {};
			float pan[2] = {};
			float cellSize = 1.0f;
			float padding[3] = {};
			float backgroundColor[4] = { 14.0f / 255.0f, 15.0f / 255.0f, 17.0f / 255.0f, 1.0f };
			float checkerColor[4] = { 19.0f / 255.0f, 20.0f / 255.0f, 23.0f / 255.0f, 1.0f };
		};

		struct alignas(16) CanvasConstants {
			float pan[2] = {};
			float canvasSize[2] = {};
			float zoom = 1.0f;
			float dpr = 1.0f;
			float padding[2] = {};
			float borderColor[4] = { 0.43f, 0.43f, 0.50f, 0.50f }; // Border grey
		};

		struct alignas(16) GizmoConstants {
			float rect[4] = {};
			float handleHalfSize = 0.0f;
			float outlineThickness = 0.0f;
			float handleBorderThickness = 0.0f;
			float padding = 0.0f;
			float outlineColor[4] = { 0.26f, 0.59f, 0.98f, 1.0f };  // Selection blue
			float handleFill[4] = { 1.0f, 1.0f, 1.0f, 1.0f };       // White
			float handleBorder[4] = { 0.26f, 0.59f, 0.98f, 1.0f };
		};

		struct alignas(16) SnapGridConstants {
			float pan[2] = {};
			float canvasSize[2] = {};
			float zoom = 1.0f;
			float dpr = 1.0f;
			float origin[2] = {};
			float cellSize[2] = { 1.0f, 1.0f };
			float padding[2] = {};
			float color[4] = { 1.0f, 1.0f, 1.0f, 0.18f };
		};

		static_assert(sizeof(GridConstants) == 64);
		static_assert(sizeof(SnapGridConstants) == 64);
		static_assert(sizeof(CanvasConstants) == 48);
		static_assert(sizeof(GizmoConstants) == 64 + 16);

		rend::FullscreenPass gridPass_;
		rend::FullscreenPass canvasPass_;
		rend::FullscreenPass snapGridPass_;
		rend::FullscreenPass gizmoPass_;

		rend::SamplerStateHandle sampler_;
		rend::BlendStateHandle blendState_;
	public:
		// Background of the grid and the clear color of the swap chain.
		static constexpr float BACKGROUND_COLOR[3] = { 14.0f / 255.0f, 15.0f / 255.0f, 17.0f / 255.0f };

		[[nodiscard]] bool initialize(rend::ResourceManager& resourceManager);

		void render(rend::SwapChain& swapChain, const ViewState& state);
	};
}
