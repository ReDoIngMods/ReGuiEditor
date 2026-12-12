#include "TitleBar.hpp"

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QEvent>

#include <algorithm>
#include <QtGui/QGuiApplication>
#include <QtGui/QMouseEvent>
#include <QtGui/QWindow>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QToolButton>


constexpr int BUTTON_WIDTH = 40;
// The window buttons use VS Code's icons.
constexpr const char* WINDOW_ICON_DIRECTORY = "$RGE_DATA/Icons/";

ui::TitleBar::TitleBar(QWidget& window, IconCache& icons, const TitleBarOptions& options) : QWidget(&window), window_(window), icons_(icons) {
	fixHeight(this, BAR_HEIGHT);
	this->setAutoFillBackground(true);
	this->setObjectName("TitleBar");

	const QColor tint(0xE3, 0xE5, 0xE8);

	QLabel* logo = new QLabel(this);
	logo->setPixmap(QGuiApplication::windowIcon().pixmap(QSize(16, 16)));
	logo->setContentsMargins(SPACE_3, 0, SPACE_2, 0);

	this->title_ = new QLabel(window.windowTitle(), this);
	this->title_->setAlignment(Qt::AlignCenter);
	this->title_->setAttribute(Qt::WA_TransparentForMouseEvents);

	const auto makeButton = [&](const char* icon, const char* name) -> QToolButton* {
		QToolButton* button = new QToolButton(this);
		button->setObjectName(name);
		button->setIcon(this->icons_.icon(std::string(WINDOW_ICON_DIRECTORY) + icon, 16, tint));
		button->setIconSize(QSize(16, 16));
		fixSize(button, BUTTON_WIDTH, BAR_HEIGHT);
		button->setFocusPolicy(Qt::NoFocus);
		return button;
	};

	QHBoxLayout* layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(logo);

	if (options.hasMenu) {
		this->menuBar_ = new QMenuBar(this);
		this->menuBar_->setNativeMenuBar(false);
		fixHeight(this->menuBar_, BAR_HEIGHT);
		layout->addWidget(this->menuBar_);
	}

	layout->addStretch(1);

	if (options.canMinimize) {
		QToolButton* minimize = makeButton("chrome-minimize.svg", "TitleMinimize");
		layout->addWidget(minimize);
		QObject::connect(minimize, &QToolButton::clicked, &window, &QWidget::showMinimized);
	}

	if (options.canMaximize) {
		this->maximize_ = makeButton("chrome-maximize.svg", "TitleMaximize");
		layout->addWidget(this->maximize_);
		QObject::connect(this->maximize_, &QToolButton::clicked, this, [this]() -> void {
			if (this->window_.isMaximized())
				this->window_.showNormal();
			else
				this->window_.showMaximized();
		});
	}

	QToolButton* close = makeButton("chrome-close.svg", "TitleClose");
	layout->addWidget(close);

	this->title_->lower();

	QObject::connect(close, &QToolButton::clicked, &window, &QWidget::close);
	QObject::connect(&window, &QWidget::windowTitleChanged, this->title_, &QLabel::setText);

	window.installEventFilter(this);
}

void ui::TitleBar::updateMaximizeIcon() {
	if (!this->maximize_)
		return;

	const char* icon = this->window_.isMaximized() ? "chrome-restore.svg" : "chrome-maximize.svg";
	this->maximize_->setIcon(this->icons_.icon(std::string(WINDOW_ICON_DIRECTORY) + icon, 16, QColor(0xE3, 0xE5, 0xE8)));
}

bool ui::TitleBar::eventFilter(QObject* watched, QEvent* event) {
	if (watched == &this->window_ && event->type() == QEvent::WindowStateChange)
		this->updateMaximizeIcon();

	return QWidget::eventFilter(watched, event);
}

void ui::TitleBar::resizeEvent(QResizeEvent* event) {
	QWidget::resizeEvent(event);
	this->title_->setGeometry(this->rect());
}

void ui::TitleBar::mousePressEvent(QMouseEvent* event) {
	// A maximized window stays put until the user drags; then it is restored under the cursor, like a native one.
	if (event->button() == Qt::LeftButton && this->window_.windowHandle() && !this->window_.isMaximized())
		this->window_.windowHandle()->startSystemMove();

	QWidget::mousePressEvent(event);
}

void ui::TitleBar::mouseMoveEvent(QMouseEvent* event) {
	if ((event->buttons() & Qt::LeftButton) && this->window_.isMaximized() && this->window_.windowHandle()) {
		// Place the restored window so the cursor stays at the same relative spot on the title bar.
		const QSize restored = this->window_.normalGeometry().size();
		const double fraction = static_cast<double>(event->position().x()) / std::max(1, this->width());
		const QPoint topLeft = event->globalPosition().toPoint() - QPoint(static_cast<int>(restored.width() * fraction), static_cast<int>(event->position().y()));

		this->window_.showNormal();
		this->window_.setGeometry(QRect(topLeft, restored));
		this->window_.windowHandle()->startSystemMove();
	}

	QWidget::mouseMoveEvent(event);
}

void ui::TitleBar::mouseDoubleClickEvent(QMouseEvent* event) {
	if (event->button() == Qt::LeftButton && this->maximize_)
		this->maximize_->click();

	QWidget::mouseDoubleClickEvent(event);
}
