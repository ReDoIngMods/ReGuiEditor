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

QPointF ui::SelectionGizmo::getGridOrigin(const std::optional<editor::WidgetBounds>& parentPixels, const QSizeF& scale) {
	if (!parentPixels || scale.width() <= 0.0 || scale.height() <= 0.0)
		return { 0.0, 0.0 };

	return { parentPixels->x / scale.width(), parentPixels->y / scale.height() };
}

float ui::SelectionGizmo::snapEdge(float edge, float origin, int step) {
	const int local = static_cast<int>(std::lround(edge - origin));
	return static_cast<float>(editor::GridSnap::toGrid(local, step)) + origin;
}

ui::EdgeDeltas ui::SelectionGizmo::snapEdgeDeltas(int edges, const editor::WidgetBounds& start, EdgeDeltas deltas, const QPointF& origin, int step) {
	const float originX = static_cast<float>(origin.x());
	const float originY = static_cast<float>(origin.y());

	if (edges == EDGE_ALL) {
		// The size stays, so only the top left corner snaps.
		deltas.left = deltas.right = snapEdge(start.x + deltas.left, originX, step) - start.x;
		deltas.top = deltas.bottom = snapEdge(start.y + deltas.top, originY, step) - start.y;
		return deltas;
	}

	if (edges & EDGE_LEFT) deltas.left = snapEdge(start.x + deltas.left, originX, step) - start.x;
	if (edges & EDGE_RIGHT) deltas.right = snapEdge(start.x + start.width + deltas.right, originX, step) - (start.x + start.width);
	if (edges & EDGE_TOP) deltas.top = snapEdge(start.y + deltas.top, originY, step) - start.y;
	if (edges & EDGE_BOTTOM) deltas.bottom = snapEdge(start.y + start.height + deltas.bottom, originY, step) - (start.y + start.height);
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

void ui::SelectionGizmo::updateDeltas(const ViewportCamera& camera, const QSizeF& renderTargetSize, int snapStep, const QPointF& mouse) {
	Drag& drag = *this->drag_;

	const QSizeF scale = getLayoutScale(renderTargetSize);
	const float scaleX = static_cast<float>(scale.width());
	const float scaleY = static_cast<float>(scale.height());

	// The mouse travel in layout units.
	const float mouseDeltaX = static_cast<float>(mouse.x() - drag.startMouse.x()) / (camera.zoom * scaleX);
	const float mouseDeltaY = static_cast<float>(mouse.y() - drag.startMouse.y()) / (camera.zoom * scaleY);

	EdgeDeltas deltas = getEdgeDeltas(drag.edges, mouseDeltaX, mouseDeltaY);
	if (snapStep > 0)
		deltas = snapEdgeDeltas(drag.edges, drag.startBounds, deltas, getGridOrigin(this->document_.getSelection().getParentBounds(), scale), snapStep);

	if (drag.edges != EDGE_ALL)
		deltas = clampEdgeDeltas(drag.startBounds, deltas);

	drag.deltas = deltas;
}

void ui::SelectionGizmo::move(const ViewportCamera& camera, const QSizeF& renderTargetSize, int snapStep, const QPointF& mouse) {
	if (!this->drag_)
		return;

	// The widget may be gone (deleted, or another selected) while the mouse is down.
	const QSizeF scale = getLayoutScale(renderTargetSize);
	if (!toLayoutUnits(this->document_.getSelection().getBounds(), scale)) {
		this->drag_.reset();
		return;
	}

	this->updateDeltas(camera, renderTargetSize, snapStep, mouse);
}

bool ui::SelectionGizmo::release(const ViewportCamera& camera, const QSizeF& renderTargetSize, int snapStep, const QPointF& mouse) {
	if (!this->drag_)
		return false;

	this->move(camera, renderTargetSize, snapStep, mouse);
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

bool ui::SelectionGizmo::nudge(const QSizeF& renderTargetSize, int key, Qt::KeyboardModifiers modifiers, int gridStep) {
	if (this->drag_ || (key != Qt::Key_Left && key != Qt::Key_Right && key != Qt::Key_Up && key != Qt::Key_Down))
		return false;

	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<editor::WidgetBounds> bounds = toLayoutUnits(this->document_.getSelection().getBounds(), scale);
	if (!bounds)
		return false;

	const QPointF origin = getGridOrigin(this->document_.getSelection().getParentBounds(), scale);
	const int left = static_cast<int>(std::lround(bounds->x - origin.x()));
	const int top = static_cast<int>(std::lround(bounds->y - origin.y()));
	const int right = static_cast<int>(std::lround(bounds->x + bounds->width - origin.x()));
	const int bottom = static_cast<int>(std::lround(bounds->y + bounds->height - origin.y()));

	const bool isHorizontal = key == Qt::Key_Left || key == Qt::Key_Right;
	const bool isForward = key == Qt::Key_Right || key == Qt::Key_Down;
	const bool isShift = (modifiers & Qt::ShiftModifier) != 0;
	const bool isControl = (modifiers & Qt::ControlModifier) != 0;
	const int unit = isForward ? 1 : -1;
	const editor::GridSnap::Line line = isForward ? editor::GridSnap::Line::Next : editor::GridSnap::Line::Previous;

	EdgeDeltas deltas;
	if (isControl && isShift) {
		// Resize by one unit.
		(isHorizontal ? deltas.right : deltas.bottom) = static_cast<float>(unit);
	} else if (isControl) {
		// Put the right or bottom edge on the previous or next grid line.
		if (isHorizontal)
			deltas.right = static_cast<float>(editor::GridSnap::toGrid(right, gridStep, line) - right);
		else
			deltas.bottom = static_cast<float>(editor::GridSnap::toGrid(bottom, gridStep, line) - bottom);
	} else if (isShift) {
		// Move by one unit.
		(isHorizontal ? deltas.left : deltas.top) = static_cast<float>(unit);
		(isHorizontal ? deltas.right : deltas.bottom) = static_cast<float>(unit);
	} else {
		// Put the left or top edge on the previous or next grid line.
		const float change = isHorizontal ? static_cast<float>(editor::GridSnap::toGrid(left, gridStep, line) - left) : static_cast<float>(editor::GridSnap::toGrid(top, gridStep, line) - top);
		(isHorizontal ? deltas.left : deltas.top) = change;
		(isHorizontal ? deltas.right : deltas.bottom) = change;
	}

	if (isControl)
		deltas = clampEdgeDeltas(*bounds, deltas);

	(void)this->document_.getSelection().transform(deltas.left, deltas.top, deltas.right, deltas.bottom);
	return true;
}

ui::SnapGrid ui::SelectionGizmo::getSnapGrid(const QSizeF& renderTargetSize, int step) const {
	SnapGrid grid;
	if (step < 1)
		return grid;

	const QSizeF scale = getLayoutScale(renderTargetSize);
	const QPointF origin = getGridOrigin(this->document_.getSelection().getParentBounds(), scale);
	grid.origin = { origin.x() * scale.width(), origin.y() * scale.height() };
	grid.cell = { step * scale.width(), step * scale.height() };
	return grid;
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
