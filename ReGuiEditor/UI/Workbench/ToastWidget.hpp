#pragma once
#include <QtWidgets/QFrame>

#include <functional>

namespace ui {
	// Reports the pointer and clicks to whoever owns the toast.
	class ToastWidget final : public QFrame {
	protected:
		// A plain QFrame leaves the style sheet's background out; this draws it, rounded corners included.
		void paintEvent(QPaintEvent*) override;
		void mousePressEvent(QMouseEvent* event) override;
		void enterEvent(QEnterEvent*) override;
		void leaveEvent(QEvent*) override;
	public:
		using QFrame::QFrame;

		std::function<void()> onClicked;
		std::function<void()> onEnter;
		std::function<void()> onLeave;
	};
}
