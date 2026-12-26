#include "SelectionGizmo.hpp"

#include <Editor/Document/Document.hpp>
#include <Editor/Document/Selection.hpp>
#include <Editor/Snapping/GridSnap.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

QSizeF ui::SelectionGizmo::getLayoutScale(const QSizeF& renderTargetSize) {
	const double scale = renderTargetSize.height() / LAYOUT_VIEW_HEIGHT;
	return { scale, scale };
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

editor::EdgeDeltas ui::SelectionGizmo::getEdgeDeltas(int edges, float mouseDeltaX, float mouseDeltaY) {
	editor::EdgeDeltas deltas;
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

editor::EdgeDeltas ui::SelectionGizmo::snapEdgeDeltas(int edges, const editor::WidgetBounds& start, editor::EdgeDeltas deltas, const QPointF& origin, int step) {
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

editor::EdgeDeltas ui::SelectionGizmo::clampEdgeDeltas(const editor::WidgetBounds& start, editor::EdgeDeltas deltas) {
	deltas.left = std::min(deltas.left, start.width - MIN_WIDGET_SIZE + deltas.right);
	deltas.right = std::max(deltas.right, MIN_WIDGET_SIZE - start.width + deltas.left);
	deltas.top = std::min(deltas.top, start.height - MIN_WIDGET_SIZE + deltas.bottom);
	deltas.bottom = std::max(deltas.bottom, MIN_WIDGET_SIZE - start.height + deltas.top);
	return deltas;
}

std::vector<editor::EdgeDeltas> ui::SelectionGizmo::getMemberDeltas(int edges, const editor::WidgetBounds& group, const std::vector<editor::WidgetBounds>& members, const editor::EdgeDeltas& groupDeltas) {
	if (edges == EDGE_ALL || members.size() == 1)
		return std::vector<editor::EdgeDeltas>(members.size(), groupDeltas);

	const editor::WidgetBounds resized = applyEdgeDeltas(group, groupDeltas);
	const float scaleX = group.width > 0.0f ? resized.width / group.width : 1.0f;
	const float scaleY = group.height > 0.0f ? resized.height / group.height : 1.0f;

	std::vector<editor::EdgeDeltas> result;
	result.reserve(members.size());
	for (const editor::WidgetBounds& member : members) {
		const float left = std::round(resized.x + (member.x - group.x) * scaleX);
		const float top = std::round(resized.y + (member.y - group.y) * scaleY);
		const float right = std::round(resized.x + (member.x + member.width - group.x) * scaleX);
		const float bottom = std::round(resized.y + (member.y + member.height - group.y) * scaleY);

		result.push_back(clampEdgeDeltas(member, { left - member.x, top - member.y, right - (member.x + member.width), bottom - (member.y + member.height) }));
	}

	return result;
}

std::optional<std::vector<editor::WidgetBounds>> ui::SelectionGizmo::getMembers(const QSizeF& scale) const {
	std::vector<editor::WidgetBounds> members;
	for (const std::optional<editor::WidgetBounds>& pixels : this->document_.getSelection().getMemberBounds()) {
		const std::optional<editor::WidgetBounds> layout = toLayoutUnits(pixels, scale);
		if (!layout)
			return std::nullopt;

		members.push_back(*layout);
	}

	if (members.empty())
		return std::nullopt;

	return members;
}

editor::WidgetBounds ui::SelectionGizmo::applyEdgeDeltas(editor::WidgetBounds bounds, const editor::EdgeDeltas& deltas) {
	bounds.x += deltas.left;
	bounds.y += deltas.top;
	bounds.width += deltas.right - deltas.left;
	bounds.height += deltas.bottom - deltas.top;
	return bounds;
}

bool ui::SelectionGizmo::press(const ViewportCamera& camera, const QSizeF& renderTargetSize, const QPointF& mouse, bool canGrabBody) {
	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<editor::WidgetBounds> bounds = toLayoutUnits(this->document_.getSelection().getGroupBounds(), scale);
	const std::optional<std::vector<editor::WidgetBounds>> members = this->getMembers(scale);
	if (!bounds || !members) {
		this->drag_.reset();
		return false;
	}

	const int edges = hitTest(toScreenRect(camera, *bounds, scale), mouse);
	if (edges == 0 || (edges == EDGE_ALL && !canGrabBody))
		return false;

	Drag drag;
	drag.edges = edges;
	drag.startMouse = mouse;
	drag.startBounds = *bounds;
	drag.startMembers = *members;
	drag.memberDeltas.assign(members->size(), editor::EdgeDeltas());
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

	editor::EdgeDeltas deltas = getEdgeDeltas(drag.edges, mouseDeltaX, mouseDeltaY);
	if (snapStep > 0)
		deltas = snapEdgeDeltas(drag.edges, drag.startBounds, deltas, getGridOrigin(this->document_.getSelection().getParentBounds(), scale), snapStep);

	if (drag.edges != EDGE_ALL)
		deltas = clampEdgeDeltas(drag.startBounds, deltas);

	drag.deltas = deltas;
	drag.memberDeltas = getMemberDeltas(drag.edges, drag.startBounds, drag.startMembers, deltas);
}

void ui::SelectionGizmo::move(const ViewportCamera& camera, const QSizeF& renderTargetSize, int snapStep, const QPointF& mouse) {
	if (!this->drag_)
		return;

	// The widget may be gone (deleted, or another selected) while the mouse is down.
	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<std::vector<editor::WidgetBounds>> members = this->getMembers(scale);
	if (!members || members->size() != this->drag_->startMembers.size()) {
		this->drag_.reset();
		return;
	}

	// Snapping would move a widget that is off the grid on a mere click, so nothing moves before the mouse has travelled.
	Drag& drag = *this->drag_;
	if (!drag.isDragging) {
		const QPointF travel = mouse - drag.startMouse;
		if (travel.x() * travel.x() + travel.y() * travel.y() <= CLICK_SLOP * CLICK_SLOP)
			return;

		drag.isDragging = true;
	}

	this->updateDeltas(camera, renderTargetSize, snapStep, mouse);

	// The widgets follow the mouse: only what is new since the last move is applied.
	std::vector<editor::EdgeDeltas> step(drag.memberDeltas.size());
	bool isMoving = false;
	for (size_t index = 0; index < step.size(); ++index) {
		const editor::EdgeDeltas applied = drag.applied.empty() ? editor::EdgeDeltas() : drag.applied[index];
		step[index] = { drag.memberDeltas[index].left - applied.left, drag.memberDeltas[index].top - applied.top, drag.memberDeltas[index].right - applied.right, drag.memberDeltas[index].bottom - applied.bottom };
		isMoving = isMoving || !step[index].isZero();
	}

	if (!isMoving)
		return;

	if (drag.applied.empty()) {
		this->document_.getSelection().beginChangeGroup();
		drag.applied.assign(step.size(), editor::EdgeDeltas());
	}

	(void)this->document_.getSelection().transformMembers(step);
	drag.applied = drag.memberDeltas;
}

bool ui::SelectionGizmo::release(const ViewportCamera& camera, const QSizeF& renderTargetSize, int snapStep, const QPointF& mouse) {
	if (!this->drag_)
		return false;

	this->move(camera, renderTargetSize, snapStep, mouse);
	if (!this->drag_)
		return false;

	const Drag finished = *this->drag_;
	this->drag_.reset();

	if (!finished.applied.empty()) {
		this->document_.getSelection().endChangeGroup();
		return false;
	}

	// Pressing the body and letting go without moving is a click, not a move.
	return finished.edges == EDGE_ALL;
}

bool ui::SelectionGizmo::nudge(const QSizeF& renderTargetSize, int key, Qt::KeyboardModifiers modifiers, int gridStep) {
	if (this->drag_ || (key != Qt::Key_Left && key != Qt::Key_Right && key != Qt::Key_Up && key != Qt::Key_Down))
		return false;

	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<editor::WidgetBounds> bounds = toLayoutUnits(this->document_.getSelection().getGroupBounds(), scale);
	const std::optional<std::vector<editor::WidgetBounds>> members = this->getMembers(scale);
	if (!bounds || !members)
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

	editor::EdgeDeltas deltas;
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

	(void)this->document_.getSelection().transformMembers(getMemberDeltas(isControl ? (isHorizontal ? EDGE_RIGHT : EDGE_BOTTOM) : EDGE_ALL, *bounds, *members, deltas));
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
	const bool hasMoved = wasDragging && !this->drag_->applied.empty();
	this->drag_.reset();

	// What the drag moved is taken back: it was one undo step.
	if (hasMoved) {
		this->document_.getSelection().endChangeGroup();
		(void)this->document_.undo();
	}

	return wasDragging;
}

std::optional<Qt::CursorShape> ui::SelectionGizmo::getCursor(const ViewportCamera& camera, const QSizeF& renderTargetSize, const QPointF& mouse) const {
	if (this->drag_)
		return getCursorShape(this->drag_->edges);

	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<editor::WidgetBounds> bounds = toLayoutUnits(this->document_.getSelection().getGroupBounds(), scale);
	if (!bounds)
		return std::nullopt;

	const int edges = hitTest(toScreenRect(camera, *bounds, scale), mouse);
	if (edges == 0)
		return std::nullopt;

	return getCursorShape(edges);
}

std::vector<QRectF> ui::SelectionGizmo::getMemberScreenRects(const ViewportCamera& camera, const QSizeF& renderTargetSize) const {
	std::vector<QRectF> rects;
	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<std::vector<editor::WidgetBounds>> members = this->getMembers(scale);
	if (!members || members->size() < 2)
		return rects;

	rects.reserve(members->size());
	for (const editor::WidgetBounds& member : *members)
		rects.push_back(toScreenRect(camera, member, scale));

	return rects;
}

std::optional<QRectF> ui::SelectionGizmo::getScreenRect(const ViewportCamera& camera, const QSizeF& renderTargetSize) const {
	const QSizeF scale = getLayoutScale(renderTargetSize);
	const std::optional<editor::WidgetBounds> bounds = toLayoutUnits(this->document_.getSelection().getGroupBounds(), scale);
	if (!bounds)
		return std::nullopt;

	return toScreenRect(camera, *bounds, scale);
}
