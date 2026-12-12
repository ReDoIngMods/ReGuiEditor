#pragma once
#include <QtCore/QObject>

class QEvent;
class QPoint;
class QWidget;

namespace ui {
	// Lets a frameless top-level window be resized from its edges and corners. Owned by the window.
	class WindowResizer : public QObject {
		QWidget& window_;
		bool isEdgeCursorActive_ = false;

		[[nodiscard]] Qt::Edges edgesAt(const QPoint& globalPosition) const;
	protected:
		bool eventFilter(QObject* watched, QEvent* event) override;
	public:
		explicit WindowResizer(QWidget& window);
		~WindowResizer() override;
	};
}
