#pragma once
#include <QtCore/QElapsedTimer>
#include <QtCore/QString>
#include <UI/Widgets/FramelessDialog.hpp>
#include <QtWidgets/QPushButton>

#include <string>

class QTimer;

namespace ui {
	class IconCache;

	// A button with a ring that fills from 0 to 100 while it waits to be allowed.
	class CountdownButton final : public QPushButton {
		int progress_ = 0;
	public:
		CountdownButton(const QString& text, QWidget* parent) : QPushButton(text, parent) {}

		void setProgress(int percent);

	protected:
		void paintEvent(QPaintEvent* event) override;
	};

	// Shown on its own, before the editor starts, when the file that sets what scripts may do is not the one the editor was built with.
	class EnvironmentWarning final : public FramelessDialog {
		static constexpr int WINDOW_WIDTH = 620;
		static constexpr int WAIT_MILLISECONDS = 5000;
		static constexpr int TICK_MILLISECONDS = 30;

		CountdownButton* acknowledge_ = nullptr;
		QTimer* timer_ = nullptr;
		QElapsedTimer clock_;

		EnvironmentWarning(IconCache& icons, const std::string& path, const std::string& expectedHash, const std::string& actualHash);

		void tick();
	public:
		// True when the user accepted the danger and wants to go on; false means the editor must not start.
		[[nodiscard]] static bool confirm(IconCache& icons, const std::string& path, const std::string& expectedHash, const std::string& actualHash);

	protected:
		void keyPressEvent(QKeyEvent* event) override;
	};
}
