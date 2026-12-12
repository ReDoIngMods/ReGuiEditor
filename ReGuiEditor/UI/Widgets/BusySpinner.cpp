#include "BusySpinner.hpp"

#include <UI/Workbench/Theme.hpp>
#include <UI/Widgets/Scale.hpp>

#include <QtCore/QRectF>
#include <QtGui/QColor>
#include <QtGui/QPainter>
#include <QtGui/QPen>

void ui::BusySpinner::paintEvent(QPaintEvent*) {
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);

	const QRectF bounds = QRectF(this->rect()).adjusted(2, 2, -2, -2);

	QPen pen(QColor(255, 255, 255, 30), 3);
	painter.setPen(pen);
	painter.drawEllipse(bounds);

	pen.setColor(QColor(ThemeSupport::ACCENT));
	pen.setCapStyle(Qt::RoundCap);
	painter.setPen(pen);
	painter.drawArc(bounds, -this->angle_ * 16, 100 * 16);
}

ui::BusySpinner::BusySpinner(QWidget* parent) : QWidget(parent) {
	fixSize(this, SIZE, SIZE);

	QObject::connect(&this->timer_, &QTimer::timeout, this, [this]() -> void {
		this->angle_ = (this->angle_ + 8) % 360;
		this->update();
	});
	this->timer_.start(INTERVAL_MILLISECONDS);
}
