#pragma once
#include <QtCore/QTimer>
#include <QtWidgets/QWidget>

namespace ui {
	class BusySpinner final : public QWidget {
		static constexpr int INTERVAL_MILLISECONDS = 16;

		QTimer timer_;
		int angle_ = 0;
	protected:
		void paintEvent(QPaintEvent*) override;
	public:
		static constexpr int SIZE = 24;

		explicit BusySpinner(QWidget* parent);
	};
}
