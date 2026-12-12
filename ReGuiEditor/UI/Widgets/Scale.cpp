#include "Scale.hpp"

#include <QtCore/QVariant>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>

#include <cmath>

void ui::setScale(double scale) {
	ScaleState::scale = scale;
}

double ui::getScale() {
	return ScaleState::scale;
}

int ui::px(int base) {
	if (base <= ScaleState::HAIRLINE_LIMIT)
		return base;

	return static_cast<int>(std::lround(base * ScaleState::scale));
}

void ui::fixWidth(QWidget* widget, int base) {
	widget->setProperty(ScaleState::WIDTH_PROPERTY, base);
	widget->setFixedWidth(px(base));
}

void ui::fixHeight(QWidget* widget, int base) {
	widget->setProperty(ScaleState::HEIGHT_PROPERTY, base);
	widget->setFixedHeight(px(base));
}

void ui::fixSize(QWidget* widget, int baseWidth, int baseHeight) {
	fixWidth(widget, baseWidth);
	fixHeight(widget, baseHeight);
}

void ui::rescaleFixedSizes() {
	for (QWidget* widget : QApplication::allWidgets()) {
		const QVariant width = widget->property(ScaleState::WIDTH_PROPERTY);
		if (width.isValid())
			widget->setFixedWidth(px(width.toInt()));

		const QVariant height = widget->property(ScaleState::HEIGHT_PROPERTY);
		if (height.isValid())
			widget->setFixedHeight(px(height.toInt()));
	}
}
