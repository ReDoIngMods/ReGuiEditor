#include "SelectionGizmo.hpp"

#include <Editor/Document/Document.hpp>
#include <Editor/Document/Selection.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

QSizeF ui::SelectionGizmo::getLayoutScale(const QSizeF& renderTargetSize) {
	return { renderTargetSize.width() / LAYOUT_VIEW_WIDTH, renderTargetSize.height() / LAYOUT_VIEW_HEIGHT };
}

std::optional<editor::WidgetBounds> ui::SelectionGizmo::toLayoutUnits(const std::optional<editor::WidgetBounds>& pixels, const QSizeF& scale) {
	if (!pixels || scale.width() <= 0.0 || scale.height() <= 0.0)
		return std::nullopt;

	const float scaleX = static_cast<float>(scale.width());
	const float scaleY = static_cast<float>(scale.height());
	return editor::WidgetBounds{ pixels->x / scaleX, pixels->y / scaleY, pixels->width / scaleX, pixels->height / scaleY };
}

QPointF ui::SelectionGizmo::layoutToScreen(const ViewportCamera& camera, float x, float y, const QSizeF& scale) {
	return camera.contentToView({ x * scale.width(), y * scale.height() });
}

QRectF ui::SelectionGizmo::toScreenRect(const ViewportCamera& camera, const editor::WidgetBounds& bounds, const QSizeF& scale) {
	return QRectF(
		layoutToScreen(camera, bounds.x, bounds.y, scale),
		layoutToScreen(camera, bounds.x + bounds.width, bounds.y + bounds.height, scale)
	);
}

QPointF ui::SelectionGizmo::getHandleCenter(const QRectF& rect, const SelectionHandle& handle) {
	return { rect.left() + rect.width() * handle.fractionX, rect.top() + rect.height() * handle.fractionY };
}

int ui::SelectionGizmo::hitTest(const QRectF& rect, const QPointF& mouse) {
	for (const SelectionHandle& handle : SELECTION_HANDLES) {
		const QPointF center = getHandleCenter(rect, handle);
		const double deltaX = mouse.x() - center.x();
		const double deltaY = mouse.y() - center.y();
		if (deltaX * deltaX + deltaY * deltaY <= HANDLE_HIT_RADIUS * HANDLE_HIT_RADIUS)
			return handle.edges;
	}

	if (mouse.x() >= rect.left() && mouse.x() <= rect.right() && mouse.y() >= rect.top() && mouse.y() <= rect.bottom())
		return EDGE_ALL;

	return 0;
}

Qt::CursorShape ui::SelectionGizmo::getCursorShape(int edges) {
	if (edges == EDGE_ALL)
		return Qt::SizeAllCursor;

	const bool isHorizontal = (edges & (EDGE_LEFT | EDGE_RIGHT)) != 0;
	const bool isVertical = (edges & (EDGE_TOP | EDGE_BOTTOM)) != 0;
	if (isHorizontal && isVertical)
		return (edges == (EDGE_LEFT | EDGE_TOP) || edges == (EDGE_RIGHT | EDGE_BOTTOM)) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;

	return isHorizontal ? Qt::SizeHorCursor : Qt::SizeVerCursor;
}

ui::EdgeDeltas ui::SelectionGizmo::getEdgeDeltas(int edges, float mouseDeltaX, float mouseDeltaY) {
	EdgeDeltas deltas;
	deltas.left = (edges & EDGE_LEFT) ? mouseDeltaX : 0.0f;
	deltas.right = (edges & EDGE_RIGHT) ? mouseDeltaX : 0.0f;
	deltas.top = (edges & EDGE_TOP) ? mouseDeltaY : 0.0f;
	deltas.bottom = (edges & EDGE_BOTTOM) ? mouseDeltaY : 0.0f;
	return deltas;
}

float ui::SelectionGizmo::snapEdge(float edge, float scale, float cellSize) {
	return std::round(edge * scale / cellSize) * cellSize / scale;
}

ui::EdgeDeltas ui::SelectionGizmo::snapEdgeDeltas(int edges, const editor::WidgetBounds& start, EdgeDeltas deltas, float scaleX, float scaleY, float cellSize) {
	if (edges == EDGE_ALL) {
		// The size stays, so only the top left corner snaps.
		deltas.left = deltas.right = snapEdge(start.x + deltas.left, scaleX, cellSize) - start.x;
		deltas.top = deltas.bottom = snapEdge(start.y + deltas.top, scaleY, cellSize) - start.y;
		return deltas;
	}

	if (edges & EDGE_LEFT) deltas.left = snapEdge(start.x + deltas.left, scaleX, cellSize) - start.x;
	if (edges & EDGE_RIGHT) deltas.right = snapEdge(start.x + start.width + deltas.right, scaleX, cellSize) - (start.x + start.width);
	if (edges & EDGE_TOP) deltas.top = snapEdge(start.y + deltas.top, scaleY, cellSize) - start.y;
	if (edges & EDGE_BOTTOM) deltas.bottom = snapEdge(start.y + start.height + deltas.bottom, scaleY, cellSize) - (start.y + start.height);
	return deltas;
}

ui::EdgeDeltas ui::SelectionGizmo::clampEdgeDeltas(const editor::WidgetBounds& start, EdgeDeltas deltas) {
	deltas.left = std::min(deltas.left, start.width - MIN_WIDGET_SIZE + deltas.right);
	deltas.right = std::max(deltas.right, MIN_WIDGET_SIZE - start.width + deltas.left);
	deltas.top = std::min(deltas.top, start.height - MIN_WIDGET_SIZE + deltas.bottom);
	deltas.bottom = std::max(deltas.bottom, MIN_WIDGET_SIZE - start.height + deltas.top);
	return deltas;
}

editor::WidgetBounds ui::SelectionGizmo::applyEdgeDeltas(editor::WidgetBounds bounds, const EdgeDeltas& deltas) {
	bounds.x += deltas.left;
	bounds.y += deltas.top;
	bounds.width += deltas.right - deltas.left;
	bounds.height += deltas.bottom - deltas.top;
	return bounds;
}

bool ui::SelectionGizmo::press(const ViewportCamera& camera, const QSizeF& renderTargetSize, const QPointF& mouse) {
	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<editor::WidgetBounds> bounds = toLayoutUnits(this->document_.getSelection().getBounds(), scale);
	if (!bounds) {
		this->drag_.reset();
		return false;
	}

	const int edges = hitTest(toScreenRect(camera, *bounds, scale), mouse);
	if (edges == 0)
		return false;

	Drag drag;
	drag.edges = edges;
	drag.startMouse = mouse;
	drag.startBounds = *bounds;
	this->drag_ = drag;
	return true;
}

void ui::SelectionGizmo::updateDeltas(const ViewportCamera& camera, const QSizeF& renderTargetSize, float snapCellSize, const QPointF& mouse) {
	Drag& drag = *this->drag_;

	const QSizeF scale = getLayoutScale(renderTargetSize);
	const float scaleX = static_cast<float>(scale.width());
	const float scaleY = static_cast<float>(scale.height());

	// The mouse travel in layout units.
	const float mouseDeltaX = static_cast<float>(mouse.x() - drag.startMouse.x()) / (camera.zoom * scaleX);
	const float mouseDeltaY = static_cast<float>(mouse.y() - drag.startMouse.y()) / (camera.zoom * scaleY);

	EdgeDeltas deltas = getEdgeDeltas(drag.edges, mouseDeltaX, mouseDeltaY);
	if (snapCellSize > 0.0f)
		deltas = snapEdgeDeltas(drag.edges, drag.startBounds, deltas, scaleX, scaleY, snapCellSize);

	if (drag.edges != EDGE_ALL)
		deltas = clampEdgeDeltas(drag.startBounds, deltas);

	drag.deltas = deltas;
}

void ui::SelectionGizmo::move(const ViewportCamera& camera, const QSizeF& renderTargetSize, float snapCellSize, const QPointF& mouse) {
	if (!this->drag_)
		return;

	// The widget may be gone (deleted, or another selected) while the mouse is down.
	const QSizeF scale = getLayoutScale(renderTargetSize);
	if (!toLayoutUnits(this->document_.getSelection().getBounds(), scale)) {
		this->drag_.reset();
		return;
	}

	this->updateDeltas(camera, renderTargetSize, snapCellSize, mouse);
}

bool ui::SelectionGizmo::release(const ViewportCamera& camera, const QSizeF& renderTargetSize, float snapCellSize, const QPointF& mouse) {
	if (!this->drag_)
		return false;

	this->move(camera, renderTargetSize, snapCellSize, mouse);
	if (!this->drag_)
		return false;

	const Drag finished = *this->drag_;
	this->drag_.reset();

	// Pressing the body and letting go without moving is a click, not a move.
	if (finished.edges == EDGE_ALL && finished.deltas.left == 0.0f && finished.deltas.top == 0.0f)
		return true;

	(void)this->document_.getSelection().transform(finished.deltas.left, finished.deltas.top, finished.deltas.right, finished.deltas.bottom);
	return false;
}

bool ui::SelectionGizmo::cancel() {
	const bool wasDragging = this->drag_.has_value();
	this->drag_.reset();
	return wasDragging;
}

std::optional<Qt::CursorShape> ui::SelectionGizmo::getCursor(const ViewportCamera& camera, const QSizeF& renderTargetSize, const QPointF& mouse) const {
	if (this->drag_)
		return getCursorShape(this->drag_->edges);

	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<editor::WidgetBounds> bounds = toLayoutUnits(this->document_.getSelection().getBounds(), scale);
	if (!bounds)
		return std::nullopt;

	const int edges = hitTest(toScreenRect(camera, *bounds, scale), mouse);
	if (edges == 0)
		return std::nullopt;

	return getCursorShape(edges);
}

std::optional<QRectF> ui::SelectionGizmo::getScreenRect(const ViewportCamera& camera, const QSizeF& renderTargetSize) const {
	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<editor::WidgetBounds> bounds = toLayoutUnits(this->document_.getSelection().getBounds(), scale);
	if (!bounds)
		return std::nullopt;

	const editor::WidgetBounds displayed = this->drag_ ? applyEdgeDeltas(this->drag_->startBounds, this->drag_->deltas) : *bounds;
	return toScreenRect(camera, displayed, scale);
}
