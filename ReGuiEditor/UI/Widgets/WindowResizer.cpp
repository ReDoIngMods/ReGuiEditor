#include "WindowResizer.hpp"

#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QEvent>
#include <QtCore/QPoint>
#include <QtGui/QGuiApplication>
#include <QtGui/QMouseEvent>
#include <QtGui/QWindow>
#include <QtWidgets/QWidget>


constexpr int MARGIN = ui::SPACE_2;

ui::WindowResizer::WindowResizer(QWidget& window) : QObject(&window), window_(window) {
	QGuiApplication::instance()->installEventFilter(this);
}

ui::WindowResizer::~WindowResizer() {
	if (this->isEdgeCursorActive_)
		QGuiApplication::restoreOverrideCursor();
}

Qt::Edges ui::WindowResizer::edgesAt(const QPoint& globalPosition) const {
	if (!this->window_.isWindow() || this->window_.isMaximized() || this->window_.isFullScreen())
		return {};

	const QRect frame = this->window_.frameGeometry();
	if (!frame.contains(globalPosition))
		return {};

	Qt::Edges edges;
	if (globalPosition.x() < frame.left() + MARGIN) edges |= Qt::LeftEdge;
	if (globalPosition.x() > frame.right() - MARGIN) edges |= Qt::RightEdge;
	if (globalPosition.y() < frame.top() + MARGIN) edges |= Qt::TopEdge;
	if (globalPosition.y() > frame.bottom() - MARGIN) edges |= Qt::BottomEdge;
	return edges;
}

bool ui::WindowResizer::eventFilter(QObject* watched, QEvent* event) {
	const QEvent::Type type = event->type();
	const QWidget* widget = qobject_cast<QWidget*>(watched);
	const bool isOurs = widget && widget->window() == &this->window_;

	// The override cursor applies to the whole application, so it has to be dropped as soon as the pointer
	// is no longer over this window; no further mouse moves reach us once it has left.
	if (this->isEdgeCursorActive_) {
		const bool hasLeft = (type == QEvent::Leave && watched == &this->window_)
			|| (type == QEvent::WindowDeactivate && watched == &this->window_)
			|| (type == QEvent::MouseMove && !isOurs);
		if (hasLeft) {
			QGuiApplication::restoreOverrideCursor();
			this->isEdgeCursorActive_ = false;
		}
	}

	if ((type != QEvent::MouseMove && type != QEvent::MouseButtonPress) || !isOurs)
		return QObject::eventFilter(watched, event);

	const QMouseEvent* mouse = static_cast<QMouseEvent*>(event);
	const Qt::Edges edges = this->edgesAt(mouse->globalPosition().toPoint());

	if (type == QEvent::MouseMove) {
		Qt::CursorShape shape = Qt::ArrowCursor;
		if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge))
			shape = Qt::SizeFDiagCursor;
		else if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge))
			shape = Qt::SizeBDiagCursor;
		else if (edges & (Qt::LeftEdge | Qt::RightEdge))
			shape = Qt::SizeHorCursor;
		else if (edges & (Qt::TopEdge | Qt::BottomEdge))
			shape = Qt::SizeVerCursor;

		if (edges) {
			if (this->isEdgeCursorActive_)
				QGuiApplication::changeOverrideCursor(shape);
			else
				QGuiApplication::setOverrideCursor(shape);

			this->isEdgeCursorActive_ = true;
		} else if (this->isEdgeCursorActive_) {
			QGuiApplication::restoreOverrideCursor();
			this->isEdgeCursorActive_ = false;
		}
	} else if (edges && mouse->button() == Qt::LeftButton && this->window_.windowHandle()) {
		this->window_.windowHandle()->startSystemResize(edges);
		return true;
	}

	return QObject::eventFilter(watched, event);
}
