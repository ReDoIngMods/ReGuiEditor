#pragma once
#include "PresentSurface.hpp"
#include "SelectionGizmo.hpp"
#include "ViewportCamera.hpp"
#include "ViewportRenderer.hpp"

#include <QtCore/QPointF>
#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtWidgets/QWidget>

#include <Render/ResourceManager.hpp>

#include <functional>
#include <string>

class QTimer;

namespace editor {
	class Document;
}

namespace gamegui {
	class GameGui;
}

namespace rend {
	class Renderer;
}

namespace scripting {
	class LuaRuntime;
}

namespace ui {
	// A native child window that Direct3D presents into. Draws only on demand: when the document, the view or the window changes,
	// or continuously while Live Preview is on.
	class ViewportWidget : public QWidget {
		Q_OBJECT

		static constexpr float ZOOM_WHEEL_SENSITIVITY = 0.1f;
		static constexpr float ZOOM_MENU_STEP = 1.1f;
		static constexpr double CLICK_SLOP = 4.0; // The mouse travel in pixels up to which a press and a release are a click.
		static constexpr int LIVE_PREVIEW_INTERVAL_MS = 16;

		enum class Interaction {
			None,
			Pan,   // A button is down and moves the view
			Gizmo, // The left button is down and moves the selection gizmo
			Create // The left button is down and draws the rectangle of a new widget
		};

		static constexpr double LAYOUT_VIEW_HEIGHT = 720.0; // A layout is 720 units tall

		editor::Document& document_;
		gamegui::GameGui& gameGui_;
		scripting::LuaRuntime& lua_;

		PresentSurface surface_;

		ViewportRenderer viewportRenderer_;
		ViewportCamera camera_;
		SelectionGizmo gizmo_;

		// The widget type the next press-and-drag on the canvas creates. Empty for none.
		std::string createType_;
		QPointF createStart_ = { 0.0, 0.0 }; // Canvas pixels
		QPointF createEnd_ = { 0.0, 0.0 };

		// Puts the selected widget where `area` (canvas pixels) is, relative to its parent. The size too when `withSize` is set.
		void placeSelection(const QRectF& area, bool withSize);
		void finishCreate(const QPointF& position);

		QTimer* livePreviewTimer_ = nullptr;
		bool livePreview_ = true;

		bool guiDirty_ = true;
		bool redrawPending_ = false;
		bool firstFramePresented_ = false;

		// The view is fitted to the canvas once it has its real size: when the editor opens and when a layout is opened.
		bool needsFit_ = true;
		// True while the view is fitted: a resize of the view, such as maximizing the window, fits it again. Any zoom or pan by the user ends it.
		bool fitted_ = false;

		bool showGrid_ = true;
		bool snapToGrid_ = true;
		int snapGridSize_ = 5;
		bool showSnapGrid_ = true;
		bool matchResolution_ = false;

		Interaction interaction_ = Interaction::None;
		bool isPickCandidate_ = false;
		bool isAddingToSelection_ = false; // The press is a click that adds to or removes from the selection.
		QPointF pressPosition_;
		QPointF lastPosition_;

		int lastZoomPercent_ = -1;

		[[nodiscard]] QSizeF getCanvasSize() const;
		// The snap step for a drag with these modifiers: 0 while Shift is held or snapping is off.
		[[nodiscard]] int getSnapStep(Qt::KeyboardModifiers modifiers) const;

		void renderNow(bool vsync);

		void cameraChanged();
		void updateCursor(const QPointF& position);

		void pickWidget(const QPointF& position, bool addToSelection);

		// A left press: grabs the gizmo if it is under the mouse, else starts panning (and maybe a click).
		void beginPress(const QPointF& position, Qt::KeyboardModifiers modifiers);

		// Runs a canvas or resolution change on a worker thread, with a modal dialog if it takes a while. The renderer and the
		// update loop stay away from the GUI meanwhile.
		void runGameGuiTask(const QString& message, std::function<bool()> work, std::function<void(bool)> done);
	public:
		ViewportWidget(editor::Document& document, rend::Renderer& renderer, gamegui::GameGui& gameGui, scripting::LuaRuntime& lua, QWidget* parent);

		// Posts one frame. `guiChanged` also redraws the game GUI itself, not only the canvas around it.
		void requestRedraw(bool guiChanged);

		void zoomIn();
		void zoomOut();
		void resetZoom();
		void resetPan();
		void fit();

		void setShowGrid(bool enabled);
		void setSnapToGrid(bool enabled);
		void setSnapGridSize(int size);
		void setShowSnapGrid(bool enabled);
		void setLivePreview(bool enabled);

		// The next press on the canvas starts drawing a widget of this type; a drag gives it its size. An empty type ends the tool. Escape ends it too.
		void setCreateTool(const std::string& type);

		// Resizes the game GUI's canvas and fits it to the view.
		void setCanvasSize(int width, int height);
		// While on, a new canvas size also picks the MyGUI resolution that fits it. Turning it on applies to the current size.
		void setMatchResolution(bool enabled);
		// Picks the MyGUI resolution by hand. This turns Match Resolution off, since the user has taken over.
		void setResolution(int width, int height);

		[[nodiscard]] bool isShowingGrid() const { return this->showGrid_; }
		[[nodiscard]] bool isSnappingToGrid() const { return this->snapToGrid_; }
		[[nodiscard]] bool isShowingSnapGrid() const { return this->showSnapGrid_; }
		[[nodiscard]] bool isLivePreview() const;
		[[nodiscard]] bool isMatchingResolution() const { return this->matchResolution_; }
		[[nodiscard]] int getZoomPercent() const { return this->lastZoomPercent_ < 0 ? 100 : this->lastZoomPercent_; }

		[[nodiscard]] QPaintEngine* paintEngine() const override { return nullptr; }

	Q_SIGNALS:
		// The first frame reached the screen.
		void onFirstFramePresented();

		// The create tool was used or cancelled.
		void onCreateToolFinished();

		// The zoom of the canvas, in percent.
		void onZoomChanged(int percent);

		// The game GUI's canvas now has this size.
		void canvasSizeChanged(int width, int height);

		// The MyGUI resolution (the skin and font set) is now this one.
		void resolutionChanged(int width, int height);

	protected:
		void paintEvent(QPaintEvent* event) override;
		void resizeEvent(QResizeEvent* event) override;
		void showEvent(QShowEvent* event) override;
		bool event(QEvent* event) override;

		void wheelEvent(QWheelEvent* event) override;
		void mousePressEvent(QMouseEvent* event) override;
		void mouseDoubleClickEvent(QMouseEvent* event) override;
		void mouseMoveEvent(QMouseEvent* event) override;
		void mouseReleaseEvent(QMouseEvent* event) override;
		void keyPressEvent(QKeyEvent* event) override;
		void dragEnterEvent(QDragEnterEvent* event) override;
		void dragMoveEvent(QDragMoveEvent* event) override;
		void dropEvent(QDropEvent* event) override;
	};
}
