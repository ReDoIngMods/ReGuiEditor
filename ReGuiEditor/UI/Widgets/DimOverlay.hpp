#pragma once
#include <QtWidgets/QWidget>

class QEvent;

namespace ui {
	// A see-through, input-transparent top-level window over a window. It is a top-level because the viewport's native
	// child window would be drawn over any child widget.
	class DimOverlay final : public QWidget {
		static constexpr int DIM_ALPHA = 120;

		QWidget& target_;

		void follow();
	protected:
		void paintEvent(QPaintEvent*) override;
		bool eventFilter(QObject* watched, QEvent* event) override;
	public:
		static constexpr int FADE_MILLISECONDS = 150;

		explicit DimOverlay(QWidget& target);

		static void fade(QWidget* widget, double from, double to);

		void fadeIn();
		void fadeOut();
	};
}
