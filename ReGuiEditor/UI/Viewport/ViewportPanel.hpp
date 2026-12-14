#pragma once
#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtWidgets/QWidget>

#include <optional>

namespace editor {
	class CommandRegistry;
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
	class IconCache;
	class Menus;
	class TestWindow;
	class ViewportWidget;

	// The render view with its toolbar. Registers the `view.*` commands.
	class ViewportPanel : public QWidget {
		Q_OBJECT

		static constexpr int TOOLBAR_ICON_SIZE = 16;
		static constexpr int ZOOM_LABEL_WIDTH = 56;
		static constexpr int CANVAS_COMBO_WIDTH = 128;
		static constexpr int MIN_CANVAS_SIDE = 64;
		static constexpr int MAX_CANVAS_SIDE = 8192;

		editor::CommandRegistry& commands_;
		IconCache& icons_;
		rend::Renderer& renderer_;
		gamegui::GameGui& gameGui_;
		ViewportWidget* viewport_ = nullptr;
		TestWindow* testWindow_ = nullptr;

		// "1920 x 1080", "1920x1080" and "1920 * 1080" all work. Sides outside the supported range are rejected.
		[[nodiscard]] static std::optional<QSize> parseCanvasSize(const QString& text);

		void registerCommands();
		void toggleTestMode();
	public:
		ViewportPanel(editor::Document& document, editor::CommandRegistry& commands, Menus& menus, IconCache& icons, rend::Renderer& renderer, gamegui::GameGui& gameGui, scripting::LuaRuntime& lua, QWidget* parent);

		void setSnapGridSize(int size);

		[[nodiscard]] ViewportWidget* getViewportWidget() const { return this->viewport_; }

	Q_SIGNALS:
		// The first frame reached the screen.
		void onFirstFramePresented();

		// The zoom of the canvas, in percent, for the status bar.
		void onZoomChanged(int percent);

		// The game GUI's canvas now has this size.
		void canvasSizeChanged(int width, int height);
	};
}
