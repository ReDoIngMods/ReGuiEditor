#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <Platform/Security/ProtectedFiles.hpp>

#include <QtCore/QElapsedTimer>
#include <QtCore/QString>
#include <QtWidgets/QPushButton>

#include <vector>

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

	// Shown on its own, before the editor starts, when files that must never be edited are not the ones the editor was built with.
	class ProtectedFilesWarning final : public FramelessDialog {
		static constexpr int WINDOW_WIDTH = 760;
		static constexpr int TABLE_MAX_HEIGHT = 300;
		static constexpr int WAIT_MILLISECONDS = 5000;
		static constexpr int TICK_MILLISECONDS = 30;

		CountdownButton* acknowledge_ = nullptr;
		QTimer* timer_ = nullptr;
		QElapsedTimer clock_;

		ProtectedFilesWarning(IconCache& icons, const std::vector<platform::ProtectedFileViolation>& violations);

		void tick();
	public:
		// True when the user accepted the danger and wants to go on; false means the editor must not start.
		[[nodiscard]] static bool confirm(IconCache& icons, const std::vector<platform::ProtectedFileViolation>& violations);

	protected:
		void keyPressEvent(QKeyEvent* event) override;
	};
}
