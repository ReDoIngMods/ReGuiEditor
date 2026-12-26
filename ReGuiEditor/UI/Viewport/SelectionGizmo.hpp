#pragma once
#include "ViewportCamera.hpp"

#include <Editor/Document/LayoutTypes.hpp>
#include <Editor/Snapping/GridSnap.hpp>

#include <QtCore/QPointF>
#include <QtCore/QRectF>
#include <QtCore/QSizeF>
#include <QtCore/Qt>

#include <array>
#include <optional>
#include <vector>

namespace editor {
	class Document;
}

namespace ui {
	// Where the snap grid sits on the canvas, in render target pixels.
	struct SnapGrid {
		QPointF origin = { 0.0, 0.0 };
		QSizeF cell = { 0.0, 0.0 };
	};

	// The outline of the selected widgets over the canvas. One box with handles surrounds them all: its handles resize the group, its body moves it.
	// A drag only changes the widget when the mouse is released; until then the outline shows where it will end up.
	// Mouse positions and rectangles are in logical view pixels.
	class SelectionGizmo {
		static constexpr float LAYOUT_VIEW_HEIGHT = 720.0f; // A layout is 720 units tall; the width follows the aspect ratio.
		static constexpr float MIN_WIDGET_SIZE = 1.0f;
		static constexpr float HANDLE_HIT_RADIUS = 8.0f;

		static constexpr int EDGE_LEFT = 1;
		static constexpr int EDGE_RIGHT = 2;
		static constexpr int EDGE_TOP = 4;
		static constexpr int EDGE_BOTTOM = 8;
		static constexpr int EDGE_ALL = EDGE_LEFT | EDGE_RIGHT | EDGE_TOP | EDGE_BOTTOM; // Dragging the body moves the widget.

		struct SelectionHandle {
			int edges;
			float fractionX;
			float fractionY;
		};

		// Corners first, so they win over the edge handles where those meet. Same order as in viewport_gizmo.hlsl.
		static constexpr std::array<SelectionHandle, 8> SELECTION_HANDLES = { {
			{ EDGE_LEFT | EDGE_TOP, 0.0f, 0.0f },
			{ EDGE_RIGHT | EDGE_TOP, 1.0f, 0.0f },
			{ EDGE_LEFT | EDGE_BOTTOM, 0.0f, 1.0f },
			{ EDGE_RIGHT | EDGE_BOTTOM, 1.0f, 1.0f },
			{ EDGE_TOP, 0.5f, 0.0f },
			{ EDGE_BOTTOM, 0.5f, 1.0f },
			{ EDGE_LEFT, 0.0f, 0.5f },
			{ EDGE_RIGHT, 1.0f, 0.5f }
		} };

		struct Drag {
			int edges = 0;
			QPointF startMouse = { 0.0, 0.0 };
			bool isDragging = false;                        // The mouse went past the click slop; until then a press and a release are a click and move nothing.
			editor::WidgetBounds startBounds;               // The box around all selected widgets.
			std::vector<editor::WidgetBounds> startMembers; // Each selected widget, in the order of Selection::getIds().
			editor::EdgeDeltas deltas;                      // Of the box.
			std::vector<editor::EdgeDeltas> memberDeltas;   // Of each widget.
			std::vector<editor::EdgeDeltas> applied;        // What the widgets already moved by while dragging; the undo group is open once this is not empty.
		};

		// The mouse travel in pixels up to which a press on a selected widget is still a click, which picks what is under it.
		static constexpr double CLICK_SLOP = 4.0;

		editor::Document& document_;
		std::optional<Drag> drag_;

		// Layout units to render target pixels, which is how JsonGui scales a layout.
		[[nodiscard]] static QSizeF getLayoutScale(const QSizeF& renderTargetSize);

		// The document reports the rectangle in render target pixels; the gizmo works in layout units.
		[[nodiscard]] static std::optional<editor::WidgetBounds> toLayoutUnits(const std::optional<editor::WidgetBounds>& pixels, const QSizeF& scale);

		[[nodiscard]] static QPointF layoutToScreen(const ViewportCamera& camera, float x, float y, const QSizeF& scale);
		[[nodiscard]] static QRectF toScreenRect(const ViewportCamera& camera, const editor::WidgetBounds& bounds, const QSizeF& scale);
		[[nodiscard]] static QPointF getHandleCenter(const QRectF& rect, const SelectionHandle& handle);

		// The edges under the mouse: a handle, else the body (all edges), else none.
		[[nodiscard]] static int hitTest(const QRectF& rect, const QPointF& mouse);

		[[nodiscard]] static Qt::CursorShape getCursorShape(int edges);

		// The mouse travel moves the grabbed edges: all four when the body is dragged.
		[[nodiscard]] static editor::EdgeDeltas getEdgeDeltas(int edges, float mouseDeltaX, float mouseDeltaY);

		// Like the MyGUI LayoutEditor, a widget snaps in the coordinates of its parent: the grid starts at the parent's top left, and positions round to whole units.
		[[nodiscard]] static QPointF getGridOrigin(const std::optional<editor::WidgetBounds>& parentPixels, const QSizeF& scale);

		// The position of an edge after it snapped to the nearest line of the grid, which starts at `origin`.
		[[nodiscard]] static float snapEdge(float edge, float origin, int step);

		// Puts the edges that move on the lines of the grid.
		[[nodiscard]] static editor::EdgeDeltas snapEdgeDeltas(int edges, const editor::WidgetBounds& start, editor::EdgeDeltas deltas, const QPointF& origin, int step);

		// A resize may not turn the widget inside out.
		[[nodiscard]] static editor::EdgeDeltas clampEdgeDeltas(const editor::WidgetBounds& start, editor::EdgeDeltas deltas);

		// The deltas of each member for a change of the box around them. Moving gives all of them the same; resizing scales them with the box, to whole units.
		[[nodiscard]] static std::vector<editor::EdgeDeltas> getMemberDeltas(int edges, const editor::WidgetBounds& group, const std::vector<editor::WidgetBounds>& members, const editor::EdgeDeltas& groupDeltas);

		// The widgets as layout units, or nothing if any has no bounds.
		[[nodiscard]] std::optional<std::vector<editor::WidgetBounds>> getMembers(const QSizeF& scale) const;

		[[nodiscard]] static editor::WidgetBounds applyEdgeDeltas(editor::WidgetBounds bounds, const editor::EdgeDeltas& deltas);

		void updateDeltas(const ViewportCamera& camera, const QSizeF& renderTargetSize, int snapStep, const QPointF& mouse);
	public:
		explicit SelectionGizmo(editor::Document& document) : document_(document) {}

		[[nodiscard]] bool isBusy() const { return this->drag_.has_value(); }

		// Grabs a handle or the body under the mouse. False if there is nothing selected or under the mouse.
		// `canGrabBody` is false while the user adds to the selection: a press on the body is then a click on a widget, not the start of a move.
		[[nodiscard]] bool press(const ViewportCamera& camera, const QSizeF& renderTargetSize, const QPointF& mouse, bool canGrabBody);

		// `snapStep` is the spacing in layout units of the grid that the dragged edges snap to, or 0 for no snapping.
		void move(const ViewportCamera& camera, const QSizeF& renderTargetSize, int snapStep, const QPointF& mouse);

		// Finishes the drag and applies it to the widget. Returns true if the body was pressed and released without moving: the user clicked what is under the mouse.
		[[nodiscard]] bool release(const ViewportCamera& camera, const QSizeF& renderTargetSize, int snapStep, const QPointF& mouse);

		// Arrow keys, as in the MyGUI LayoutEditor: the arrows move the widget to the previous or next grid line, with Ctrl they move its right or bottom edge,
		// with Shift they move it one unit, with Ctrl and Shift they resize it one unit. True if the key was one of these and a widget is selected.
		[[nodiscard]] bool nudge(const QSizeF& renderTargetSize, int key, Qt::KeyboardModifiers modifiers, int gridStep);

		// The grid the selected widget snaps to, or the one that starts at the canvas corner if nothing is selected. Empty cells for a step below 1.
		[[nodiscard]] SnapGrid getSnapGrid(const QSizeF& renderTargetSize, int step) const;

		// Drops the drag without changing the widget. False if there was none.
		bool cancel();

		// The cursor for what is under the mouse (or being dragged), if any.
		[[nodiscard]] std::optional<Qt::CursorShape> getCursor(const ViewportCamera& camera, const QSizeF& renderTargetSize, const QPointF& mouse) const;

		// The box around the selected widgets on screen, as it will be after a pending drag. Empty if nothing is selected.
		[[nodiscard]] std::optional<QRectF> getScreenRect(const ViewportCamera& camera, const QSizeF& renderTargetSize) const;

		// The selected widgets on screen, each as it will be after a pending drag. Empty unless there are several.
		[[nodiscard]] std::vector<QRectF> getMemberScreenRects(const ViewportCamera& camera, const QSizeF& renderTargetSize) const;
	};
}
