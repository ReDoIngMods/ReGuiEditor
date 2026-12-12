#include "DimOverlay.hpp"

#include <QtCore/QEvent>
#include <QtCore/QPropertyAnimation>
#include <QtGui/QColor>
#include <QtGui/QPainter>

void ui::DimOverlay::follow() {
	this->setGeometry(this->target_.frameGeometry());
}

void ui::DimOverlay::paintEvent(QPaintEvent*) {
	QPainter painter(this);
	painter.fillRect(this->rect(), QColor(0, 0, 0, DIM_ALPHA));
}

bool ui::DimOverlay::eventFilter(QObject* watched, QEvent* event) {
	if (watched == &this->target_ && (event->type() == QEvent::Move || event->type() == QEvent::Resize))
		this->follow();

	return false;
}

ui::DimOverlay::DimOverlay(QWidget& target) : QWidget(&target, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput), target_(target) {
	this->setAttribute(Qt::WA_TranslucentBackground, true);
	this->setAttribute(Qt::WA_ShowWithoutActivating, true);

	target.installEventFilter(this);
	this->follow();
}

void ui::DimOverlay::fade(QWidget* widget, double from, double to) {
	QPropertyAnimation* animation = new QPropertyAnimation(widget, "windowOpacity", widget);
	animation->setDuration(FADE_MILLISECONDS);
	animation->setStartValue(from);
	animation->setEndValue(to);
	animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void ui::DimOverlay::fadeIn() {
	this->setWindowOpacity(0.0);
	this->show();
	fade(this, 0.0, 1.0);
}

void ui::DimOverlay::fadeOut() {
	fade(this, this->windowOpacity(), 0.0);
}
