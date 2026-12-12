#pragma once
#include <UI/Widgets/Spacing.hpp>

#include <QtWidgets/QWidget>

class QDockWidget;
class QLabel;
class QToolButton;

namespace ui {
	class IconCache;

	// Title bar of a dock widget: compact while docked, the editor's window title bar while floating.
	// Installs itself on the dock and makes the floating dock resizable. Owned by the dock.
	class DockTitleBar : public QWidget {
		static constexpr int DOCKED_HEIGHT = CONTROL_HEIGHT;
		static constexpr int FLOATING_HEIGHT = BAR_HEIGHT;
		static constexpr int DOCKED_BUTTON_WIDTH = CONTROL_HEIGHT;
		static constexpr int FLOATING_BUTTON_WIDTH = 40;
		static constexpr const char* ICON_DIRECTORY = "$RGE_DATA/Icons/fluent/";
		static constexpr const char* WINDOW_ICON_DIRECTORY = "$RGE_DATA/Icons/";

		QDockWidget& dock_;
		IconCache& icons_;

		QLabel* title_ = nullptr;
		QToolButton* float_ = nullptr;
		QToolButton* close_ = nullptr;

		void refresh();
	public:
		DockTitleBar(QDockWidget& dock, IconCache& icons);
	};
}
