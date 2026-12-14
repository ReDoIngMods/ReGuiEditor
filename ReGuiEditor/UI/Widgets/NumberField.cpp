#include "NumberField.hpp"

#include <UI/Widgets/Spacing.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/SelectAllOnFocus.hpp>

#include <QtCore/QLocale>
#include <QtGui/QDoubleValidator>
#include <QtGui/QMouseEvent>
#include <QtGui/QWheelEvent>

#include <cmath>
#include <cstdlib>

ui::NumberField::NumberField(QWidget* parent) : QLineEdit(parent) {
	auto* validator = new QDoubleValidator(this);
	validator->setNotation(QDoubleValidator::StandardNotation);
	validator->setLocale(QLocale::c());
	this->setValidator(validator);
	this->setFocusPolicy(Qt::StrongFocus);
	this->setCursor(Qt::SizeHorCursor);
	fixHeight(this, CONTROL_HEIGHT);
	this->setObjectName("PropertyInput");
	SelectAllOnFocus::install(this);

	this->showValue();

	QObject::connect(this, &QLineEdit::textEdited, this, [this] { this->edited_ = true; });
	QObject::connect(this, &QLineEdit::editingFinished, this, [this] { this->commitText(); });
}

void ui::NumberField::setDecimals(int decimals) {
	this->decimals_ = decimals;

	if (auto* validator = this->findChild<QDoubleValidator*>(QString(), Qt::FindDirectChildrenOnly))
		validator->setDecimals(decimals >= 0 ? decimals : 1000);

	this->value_ = this->normalize(this->value_);
	this->showValue();
}

void ui::NumberField::setDragSpeed(double unitsPerPixel) {
	this->dragSpeed_ = unitsPerPixel;
}

void ui::NumberField::setValue(double value) {
	this->value_ = this->normalize(value);
	this->edited_ = false;
	this->showValue();
}

double ui::NumberField::normalize(double value) const {
	return this->decimals_ == 0 ? std::round(value) : value;
}

void ui::NumberField::showValue() {
	const QString text = this->decimals_ == 0 ? QString::asprintf("%.0f", this->value_) : QString::asprintf("%g", this->value_);
	if (this->text() != text)
		this->setText(text);

	this->setCursorPosition(0);
}

void ui::NumberField::commitText() {
	if (!this->edited_)
		return;

	this->edited_ = false;

	bool ok = false;
	const double parsed = QLocale::c().toDouble(this->text(), &ok);
	if (!ok) {
		this->showValue();
		return;
	}

	this->value_ = this->normalize(parsed);
	this->showValue();

	Q_EMIT this->onValueChanged(this->value_);
	Q_EMIT this->onCommitted(this->value_);
}

void ui::NumberField::mousePressEvent(QMouseEvent* event) {
	// A focused field edits its text like any line edit.
	if (this->hasFocus() || event->button() != Qt::LeftButton) {
		QLineEdit::mousePressEvent(event);
		return;
	}

	this->pressed_ = true;
	this->dragging_ = false;
	this->pressPosition_ = event->position().toPoint();
	this->pressValue_ = this->value_;
	event->accept();
}

void ui::NumberField::mouseMoveEvent(QMouseEvent* event) {
	if (!this->pressed_) {
		QLineEdit::mouseMoveEvent(event);
		return;
	}

	const int travel = event->position().toPoint().x() - this->pressPosition_.x();
	if (!this->dragging_) {
		if (std::abs(travel) < DRAG_THRESHOLD_PIXELS)
			return;

		this->dragging_ = true;
	}

	const double value = this->normalize(this->pressValue_ + static_cast<double>(travel) * this->dragSpeed_);
	if (value != this->value_) {
		this->value_ = value;
		this->showValue();

		Q_EMIT this->onValueChanged(this->value_);
	}

	event->accept();
}

void ui::NumberField::mouseReleaseEvent(QMouseEvent* event) {
	if (!this->pressed_) {
		QLineEdit::mouseReleaseEvent(event);
		return;
	}

	const bool wasDragging = this->dragging_;
	this->pressed_ = false;
	this->dragging_ = false;
	event->accept();

	if (wasDragging) {
		if (this->value_ != this->pressValue_)
			Q_EMIT this->onCommitted(this->value_);

		return;
	}

	this->setFocus(Qt::MouseFocusReason);
	this->selectAll();
}

void ui::NumberField::wheelEvent(QWheelEvent* event) {
	// Let the surrounding scroll area scroll instead of changing a value by accident.
	event->ignore();
}
