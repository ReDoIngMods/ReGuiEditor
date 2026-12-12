#include "DockTitleBar.hpp"

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Widgets/WindowResizer.hpp>

#include <QtWidgets/QDockWidget>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QStyle>
#include <QtWidgets/QToolButton>

ui::DockTitleBar::DockTitleBar(QDockWidget& dock, IconCache& icons) : QWidget(&dock), dock_(dock), icons_(icons) {
	this->setObjectName("DockTitleBar");
	this->setAttribute(Qt::WA_StyledBackground, true);

	this->title_ = new QLabel(dock.windowTitle(), this);

	this->float_ = new QToolButton(this);
	this->float_->setObjectName("DockFloat");
	this->float_->setFocusPolicy(Qt::NoFocus);

	this->close_ = new QToolButton(this);
	this->close_->setObjectName("DockClose");
	this->close_->setToolTip(QStringLiteral("Close"));
	this->close_->setFocusPolicy(Qt::NoFocus);

	QHBoxLayout* layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(this->title_, 1);
	layout->addWidget(this->float_);
	layout->addWidget(this->close_);

	QObject::connect(this->float_, &QToolButton::clicked, &dock, [&dock]() -> void {
		dock.setFloating(!dock.isFloating());
	});
	QObject::connect(this->close_, &QToolButton::clicked, &dock, &QDockWidget::close);
	QObject::connect(&dock, &QDockWidget::topLevelChanged, this, [this]() -> void {
		this->refresh();
	});
	QObject::connect(&dock, &QWidget::windowTitleChanged, this->title_, &QLabel::setText);

	dock.setTitleBarWidget(this);
	new WindowResizer(dock);
	this->refresh();
}

void ui::DockTitleBar::refresh() {
	const bool isFloating = this->dock_.isFloating();
	const QColor tint(0xE3, 0xE5, 0xE8);
	const int buttonWidth = isFloating ? FLOATING_BUTTON_WIDTH : DOCKED_BUTTON_WIDTH;
	const int height = isFloating ? FLOATING_HEIGHT : DOCKED_HEIGHT;
	const int iconSize = isFloating ? 16 : 12;

	this->setProperty("floating", isFloating);
	fixHeight(this, height);

	this->float_->setIcon(this->icons_.icon(std::string(ICON_DIRECTORY) + (isFloating ? "chrome-restore.svg" : "window.svg"), iconSize, tint));
	this->float_->setToolTip(isFloating ? QStringLiteral("Dock") : QStringLiteral("Float"));
	this->close_->setIcon(this->icons_.icon(std::string(WINDOW_ICON_DIRECTORY) + "chrome-close.svg", iconSize, tint));

	for (QToolButton* button : { this->float_, this->close_ }) {
		button->setIconSize(QSize(iconSize, iconSize));
		fixSize(button, buttonWidth, height);
	}

	// The style sheet keys off the "floating" property.
	for (QWidget* widget : { static_cast<QWidget*>(this), static_cast<QWidget*>(this->title_) }) {
		widget->style()->unpolish(widget);
		widget->style()->polish(widget);
	}
}
