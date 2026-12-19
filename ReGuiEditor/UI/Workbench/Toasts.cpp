#include "Toasts.hpp"

#include "ToastWidget.hpp"

#include <UI/Workbench/Theme.hpp>
#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QEasingCurve>
#include <QtCore/QEvent>
#include <QtCore/QPropertyAnimation>
#include <QtCore/QTimer>
#include <QtGui/QColor>
#include <QtGui/QIcon>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>

#include <algorithm>
#include <string>

ui::Toasts::Toasts(QWidget* anchor, IconCache& icons) : QObject(anchor), anchor_(anchor), icons_(icons) {
	anchor->installEventFilter(this);
}

bool ui::Toasts::eventFilter(QObject* watched, QEvent* event) {
	if (watched == this->anchor_ && (event->type() == QEvent::Move || event->type() == QEvent::Resize))
		this->reposition(false);

	return QObject::eventFilter(watched, event);
}

ui::Toasts::TypeLook ui::Toasts::lookOf(Type type) {
	switch (type) {
	case Type::Warning: return { "warning", "$RGE_DATA/Icons/status-warning.svg", QColor(0xE6, 0xB4, 0x28), WARNING_MILLISECONDS };
	case Type::Error: return { "error", "$RGE_DATA/Icons/status-error.svg", QColor(0xE6, 0x50, 0x46), ERROR_MILLISECONDS };
	default: return { "info", "$RGE_DATA/Icons/status-info.svg", QColor(ThemeSupport::ACCENT), INFO_MILLISECONDS };
	}
}

void ui::Toasts::reposition(bool animated) {
	const QPoint corner = this->anchor_->mapToGlobal(QPoint(this->anchor_->width(), this->anchor_->height()));

	int bottom = corner.y() - TOAST_MARGIN;
	for (QFrame* toast : this->toasts_) {
		const QPoint target(corner.x() - TOAST_MARGIN - toast->width(), bottom - toast->height());
		bottom -= toast->height() + TOAST_SPACING;

		// A toast on its way out keeps going.
		if (toast->property("dismissed").toBool())
			continue;

		QPropertyAnimation* running = toast->findChild<QPropertyAnimation*>("slide");
		if (running)
			running->stop();

		if (!animated || !toast->isVisible()) {
			toast->move(target);
			continue;
		}

		if (toast->pos() == target)
			continue;

		QPropertyAnimation* slide = new QPropertyAnimation(toast, "pos", toast);
		slide->setObjectName("slide");
		slide->setDuration(SLIDE_MILLISECONDS);
		slide->setEasingCurve(QEasingCurve::OutCubic);
		slide->setStartValue(toast->pos());
		slide->setEndValue(target);
		slide->start(QAbstractAnimation::DeleteWhenStopped);
	}
}

void ui::Toasts::dismiss(QFrame* toast) {
	if (toast->property("dismissed").toBool())
		return;

	toast->setProperty("dismissed", true);

	if (QPropertyAnimation* running = toast->findChild<QPropertyAnimation*>("slide"))
		running->stop();

	QPropertyAnimation* fade = new QPropertyAnimation(toast, "windowOpacity", toast);
	fade->setDuration(SLIDE_MILLISECONDS);
	fade->setStartValue(toast->windowOpacity());
	fade->setEndValue(0.0);
	QObject::connect(fade, &QPropertyAnimation::finished, toast, &QWidget::close);
	fade->start(QAbstractAnimation::DeleteWhenStopped);

	QPropertyAnimation* slide = new QPropertyAnimation(toast, "pos", toast);
	slide->setDuration(SLIDE_MILLISECONDS);
	slide->setEasingCurve(QEasingCurve::InCubic);
	slide->setStartValue(toast->pos());
	slide->setEndValue(toast->pos() + QPoint(SLIDE_DISTANCE, 0));
	slide->start(QAbstractAnimation::DeleteWhenStopped);
}

void ui::Toasts::show(Type type, const QString& title, const QString& message, int durationMilliseconds) {
	if (static_cast<int>(this->toasts_.size()) >= MAX_TOASTS)
		this->dismiss(this->toasts_.front());

	const TypeLook look = lookOf(type);

	// A top-level window: the viewport is a native child window and would cover an ordinary child widget. It is owned by the editor's window, so it stays
	// above that window but not above the other programs on the desktop.
	ToastWidget* toast = new ToastWidget(this->anchor_, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
	toast->setObjectName("Toast");
	toast->setAttribute(Qt::WA_ShowWithoutActivating);
	toast->setAttribute(Qt::WA_DeleteOnClose);
	toast->setAttribute(Qt::WA_TranslucentBackground);
	toast->setAttribute(Qt::WA_StyledBackground);
	toast->setCursor(Qt::PointingHandCursor);

	QFrame* accent = new QFrame(toast);
	accent->setObjectName("ToastAccent");
	accent->setProperty("type", look.name);
	fixWidth(accent, ACCENT_WIDTH);

	QLabel* icon = new QLabel(toast);
	icon->setPixmap(this->icons_.icon(look.icon, ICON_SIZE, look.color).pixmap(ICON_SIZE, ICON_SIZE));
	icon->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
	fixWidth(icon, ICON_SIZE);

	QLabel* titleLabel = new QLabel(title, toast);
	titleLabel->setObjectName("ToastTitle");

	QLabel* messageLabel = new QLabel(message, toast);
	messageLabel->setObjectName("ToastMessage");
	messageLabel->setWordWrap(true);

	QVBoxLayout* text = new QVBoxLayout();
	text->setContentsMargins(0, 0, 0, 0);
	text->setSpacing(SPACE_1);
	text->addWidget(titleLabel);
	if (!message.isEmpty())
		text->addWidget(messageLabel);

	QToolButton* close = new QToolButton(toast);
	close->setObjectName("ToastClose");
	close->setIcon(this->icons_.icon("$RGE_DATA/Icons/chrome-close.svg", 12, QColor(0x8B, 0x8F, 0x96)));
	close->setIconSize(QSize(12, 12));
	fixSize(close, CONTROL_HEIGHT, CONTROL_HEIGHT);
	close->setCursor(Qt::ArrowCursor);
	close->setFocusPolicy(Qt::NoFocus);

	QHBoxLayout* content = new QHBoxLayout();
	content->setContentsMargins(SPACE_3, SPACE_3, SPACE_2, SPACE_3);
	content->setSpacing(SPACE_3);
	content->addWidget(icon, 0, Qt::AlignTop);
	content->addLayout(text, 1);
	content->addWidget(close, 0, Qt::AlignTop);

	QHBoxLayout* layout = new QHBoxLayout(toast);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(accent);
	layout->addLayout(content, 1);

	fixWidth(toast, TOAST_WIDTH);
	toast->adjustSize();

	QTimer* timer = new QTimer(toast);
	timer->setSingleShot(true);
	timer->setInterval(durationMilliseconds > 0 ? durationMilliseconds : look.milliseconds);
	QObject::connect(timer, &QTimer::timeout, toast, [this, toast]() -> void { this->dismiss(toast); });

	toast->onClicked = [this, toast]() -> void { this->dismiss(toast); };
	toast->onEnter = [timer]() -> void { timer->stop(); };
	toast->onLeave = [timer]() -> void { timer->start(); };
	QObject::connect(close, &QToolButton::clicked, toast, [this, toast]() -> void { this->dismiss(toast); });

	this->toasts_.push_back(toast);
	QObject::connect(toast, &QObject::destroyed, this, [this, toast]() -> void {
		this->toasts_.erase(std::remove(this->toasts_.begin(), this->toasts_.end(), toast), this->toasts_.end());
		this->reposition(true);
	});

	this->reposition(false);
	toast->move(toast->pos() + QPoint(SLIDE_DISTANCE, 0));

	toast->setWindowOpacity(0.0);
	toast->show();
	this->reposition(true);

	QPropertyAnimation* fadeIn = new QPropertyAnimation(toast, "windowOpacity", toast);
	fadeIn->setDuration(SLIDE_MILLISECONDS);
	fadeIn->setStartValue(0.0);
	fadeIn->setEndValue(1.0);
	fadeIn->start(QAbstractAnimation::DeleteWhenStopped);

	timer->start();
}
