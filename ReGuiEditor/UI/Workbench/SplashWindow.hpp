#pragma once
#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtGui/QPixmap>
#include <QtWidgets/QWidget>

namespace ui {
	// Frameless and always on top; ignores clicks, unlike QSplashScreen which closes on one.
	class SplashWindow final : public QWidget {
		static constexpr const char* SUBTITLE = "LAYOUT EDITOR";
		static constexpr QSize WINDOW_SIZE = QSize(560, 300);
		static constexpr int TEXT_MARGIN = SPACE_4;
		static constexpr int PROGRESS_HEIGHT = 4;

		QPixmap logo_;
		QString status_;
		double progress_ = 0.0;
	protected:
		void paintEvent(QPaintEvent*) override;
	public:
		explicit SplashWindow(const QPixmap& logo);

		void setProgress(const QString& status, double progress);
	};
}
