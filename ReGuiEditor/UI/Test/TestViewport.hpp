#pragma once
#include <UI/Viewport/PresentSurface.hpp>
#include <UI/Viewport/ViewportCamera.hpp>
#include <UI/Viewport/ViewportRenderer.hpp>

#include <QtCore/QPoint>
#include <QtWidgets/QWidget>

class QTimer;

namespace gamegui {
	class GameGui;
}

namespace rend {
	class Renderer;
}

namespace ui {
	// Shows the game GUI as the player sees it, fitted to the window, and gives it the mouse and the keyboard of the user.
	class TestViewport : public QWidget {
		static constexpr int FRAME_INTERVAL_MS = 16;
		static constexpr int OUTSIDE = -100000; // Where the mouse is for the GUI once it has left the window.

		gamegui::GameGui& gameGui_;
		PresentSurface surface_;
		ViewportRenderer viewportRenderer_;
		ViewportCamera camera_;
		QTimer* frameTimer_ = nullptr;

		// The canvas pixel under a point of the view; outside of the canvas it is beyond its edges.
		[[nodiscard]] QPoint toCanvas(const QPointF& position) const;
		[[nodiscard]] static int toScanCode(const QKeyEvent& event);

		void renderNow();
		void injectMouse(const QMouseEvent& event, bool pressed, bool released);
	public:
		TestViewport(rend::Renderer& renderer, gamegui::GameGui& gameGui, QWidget* parent);

		[[nodiscard]] QPaintEngine* paintEngine() const override { return nullptr; }

	protected:
		void paintEvent(QPaintEvent* event) override;
		void showEvent(QShowEvent* event) override;
		void hideEvent(QHideEvent* event) override;
		bool event(QEvent* event) override;
		bool focusNextPrevChild(bool next) override;

		void leaveEvent(QEvent* event) override;
		void focusOutEvent(QFocusEvent* event) override;
		void mousePressEvent(QMouseEvent* event) override;
		void mouseMoveEvent(QMouseEvent* event) override;
		void mouseReleaseEvent(QMouseEvent* event) override;
		void wheelEvent(QWheelEvent* event) override;
		void keyPressEvent(QKeyEvent* event) override;
		void keyReleaseEvent(QKeyEvent* event) override;
	};
}
