#include "TestWindow.hpp"

#include "TestViewport.hpp"

#include <Base/Automation/Automation.hpp>

#include <GameGui/GameGui.hpp>

#include <UI/Widgets/TitleBar.hpp>
#include <UI/Widgets/WindowResizer.hpp>

#include <QtGui/QGuiApplication>
#include <QtGui/QScreen>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>

ui::TestWindow::TestWindow(QWidget* parent, IconCache& icons, rend::Renderer& renderer, gamegui::GameGui& gameGui) :
	QWidget(parent, Qt::Window | Qt::FramelessWindowHint),
	gameGui_(gameGui) {

	// The 1 px margin shows the window's background as a border around the title bar and the view.
	this->setObjectName("TestWindow");
	this->setWindowTitle(WINDOW_TITLE);

	this->viewport_ = new TestViewport(renderer, gameGui, this);

	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->setContentsMargins(1, 1, 1, 1);
	layout->setSpacing(0);
	layout->addWidget(new TitleBar(*this, icons, TitleBarOptions{ false, true, true }));
	layout->addWidget(this->viewport_, 1);

	new WindowResizer(*this);
}

void ui::TestWindow::open() {
	if (!this->hasBeenShown_) {
		this->hasBeenShown_ = true;

		const QWidget* anchor = this->parentWidget();
		const QScreen* screen = anchor && anchor->screen() ? anchor->screen() : QGuiApplication::primaryScreen();
		const QRect available = screen->availableGeometry();

		// The view takes the canvas's shape, as large as fits; the title bar and borders come on top.
		const QSize chrome = this->size() - this->viewport_->size();
		const double canvasWidth = static_cast<double>(this->gameGui_.getRenderTargetWidth());
		const double canvasHeight = static_cast<double>(this->gameGui_.getRenderTargetHeight());
		const double scale = std::min({ 1.0, available.width() * SCREEN_FRACTION / canvasWidth, available.height() * SCREEN_FRACTION / canvasHeight });

		this->resize(static_cast<int>(canvasWidth * scale) + chrome.width(), static_cast<int>(canvasHeight * scale) + chrome.height());
		this->move(available.center() - QPoint(this->width() / 2, this->height() / 2));
	}

	this->show();

	// A program that works the editor must not take the focus from the user.
	if (!base::Automation::isActive()) {
		this->raise();
		this->activateWindow();
	}
}

void ui::TestWindow::showEvent(QShowEvent* event) {
	QWidget::showEvent(event);
	Q_EMIT this->onVisibilityChanged(true);
}

void ui::TestWindow::hideEvent(QHideEvent* event) {
	QWidget::hideEvent(event);
	Q_EMIT this->onVisibilityChanged(false);
}
