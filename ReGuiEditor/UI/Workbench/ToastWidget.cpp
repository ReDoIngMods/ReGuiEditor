#include "ToastWidget.hpp"

#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QStyle>
#include <QtWidgets/QStyleOption>

void ui::ToastWidget::paintEvent(QPaintEvent*) {
	QStyleOption option;
	option.initFrom(this);

	QPainter painter(this);
	this->style()->drawPrimitive(QStyle::PE_Widget, &option, &painter, this);
}

void ui::ToastWidget::mousePressEvent(QMouseEvent* event) {
	if (event->button() == Qt::LeftButton && this->onClicked)
		this->onClicked();
}

void ui::ToastWidget::enterEvent(QEnterEvent*) {
	if (this->onEnter)
		this->onEnter();
}

void ui::ToastWidget::leaveEvent(QEvent*) {
	if (this->onLeave)
		this->onLeave();
}
