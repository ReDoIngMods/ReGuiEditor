#pragma once
#include <QtCore/QPoint>
#include <QtWidgets/QLineEdit>

class QMouseEvent;
class QWheelEvent;

namespace ui {
	// A number editor: typed input, or press and drag horizontally to change the value.
	class NumberField : public QLineEdit {
		Q_OBJECT

		static constexpr int DRAG_THRESHOLD_PIXELS = 3;

		double value_ = 0.0;
		double dragSpeed_ = 0.1;
		int decimals_ = -1;

		bool edited_ = false;
		bool pressed_ = false;
		bool dragging_ = false;
		QPoint pressPosition_;
		double pressValue_ = 0.0;

		[[nodiscard]] double normalize(double value) const;
		void showValue();
		void commitText();
	public:
		explicit NumberField(QWidget* parent = nullptr);

		// 0 shows and commits whole numbers; otherwise the value is shown with "%g".
		void setDecimals(int decimals);
		void setDragSpeed(double unitsPerPixel);

		// Programmatic update: never emits a signal.
		void setValue(double value);
		[[nodiscard]] double value() const { return this->value_; }

	Q_SIGNALS:
		void onValueChanged(double value); // The user changed the value (typing or dragging).
		void onCommitted(double value);    // The user is done: Enter, focus lost after typing, or a drag released.

	protected:
		void mousePressEvent(QMouseEvent* event) override;
		void mouseMoveEvent(QMouseEvent* event) override;
		void mouseReleaseEvent(QMouseEvent* event) override;
		void wheelEvent(QWheelEvent* event) override;
	};
}
