#pragma once
#include <QtWidgets/QWidget>

namespace gamegui {
	class GameGui;
}

namespace rend {
	class Renderer;
}

namespace ui {
	class IconCache;
	class TestViewport;

	// Test Mode: a window of its own where the GUI works like it does in the game.
	class TestWindow : public QWidget {
		Q_OBJECT

		static constexpr double SCREEN_FRACTION = 0.80; // of the screen the window opens on, at most
		static constexpr const char* WINDOW_TITLE = "Test Mode";

		gamegui::GameGui& gameGui_;
		TestViewport* viewport_ = nullptr;
		bool hasBeenShown_ = false;
	public:
		TestWindow(QWidget* parent, IconCache& icons, rend::Renderer& renderer, gamegui::GameGui& gameGui);

		// Shows the window, sized to the canvas the first time, or brings it to the front.
		void open();

	Q_SIGNALS:
		// The window was shown or hidden.
		void onVisibilityChanged(bool visible);

	protected:
		void showEvent(QShowEvent* event) override;
		void hideEvent(QHideEvent* event) override;
	};
}
