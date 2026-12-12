#pragma once
#include <QtWidgets/QWidget>

class QLabel;
class QMenuBar;
class QToolButton;

namespace ui {
	class IconCache;

	// Which parts of the title bar a window wants.
	struct TitleBarOptions {
		bool hasMenu = true;
		bool canMinimize = true;
		bool canMaximize = true;
	};

	// The title bar of a frameless top-level window: icon, optional menus, centred title and the window buttons.
	class TitleBar : public QWidget {
		QWidget& window_;
		IconCache& icons_;

		QMenuBar* menuBar_ = nullptr;
		QLabel* title_ = nullptr;
		QToolButton* maximize_ = nullptr;

		void updateMaximizeIcon();
	protected:
		void mousePressEvent(QMouseEvent* event) override;
		void mouseMoveEvent(QMouseEvent* event) override;
		void mouseDoubleClickEvent(QMouseEvent* event) override;
		void resizeEvent(QResizeEvent* event) override;
		bool eventFilter(QObject* watched, QEvent* event) override;
	public:
		TitleBar(QWidget& window, IconCache& icons, const TitleBarOptions& options = {});

		// Null when the bar was created without menus.
		[[nodiscard]] QMenuBar* menuBar() const { return this->menuBar_; }
	};
}
