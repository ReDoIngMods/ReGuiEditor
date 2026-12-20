#include "NumbersEditor.hpp"

#include <UI/Widgets/NumberField.hpp>

#include <algorithm>
#include <cmath>

#include <QtCore/QSignalBlocker>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QSlider>
#include <QtWidgets/QVBoxLayout>

QLabel* ui::NumbersEditor::makeAxisTag(const QString& letter, QWidget* parent) {
	auto* tag = new QLabel(letter, parent);
	tag->setObjectName("PropertyAxis");
	tag->setProperty("axis", letter.toLower());
	return tag;
}

ui::NumbersEditor::NumbersEditor(size_t rows, size_t columns, bool integer, std::vector<QString> columnTags, QWidget* parent, std::optional<std::pair<double, double>> range) : PropertyEditor(parent), count_(rows * columns), integer_(integer) {
	auto* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setAlignment(Qt::AlignVCenter);
	layout->setSpacing(COMPONENT_SPACING);

	for (size_t row = 0; row < rows; ++row) {
		auto* line = new QHBoxLayout();
		line->setContentsMargins(0, 0, 0, 0);
		line->setSpacing(COMPONENT_SPACING);

		if (rows > 1) {
			line->addWidget(makeAxisTag(row == 0 ? "X" : "Y", this));
		}

		for (size_t column = 0; column < columns; ++column) {
			if (column < columnTags.size())
				line->addWidget(makeAxisTag(columnTags[column], this));

			auto* field = new NumberField(this);
			field->setDecimals(integer ? 0 : -1);
			field->setDragSpeed(integer ? INTEGER_DRAG_SPEED : FLOAT_DRAG_SPEED);
			field->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
			if (range && rows * columns == 1) {
				this->minimum_ = range->first;
				this->maximum_ = range->second;

				this->slider_ = new QSlider(Qt::Horizontal, this);
				this->slider_->setRange(0, SLIDER_STEPS);
				this->slider_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
				line->addWidget(this->slider_, SLIDER_STRETCH);
				line->addWidget(field, FIELD_STRETCH);

				// A drag is one undo step, however many values it commits on the way.
				QObject::connect(this->slider_, &QSlider::sliderPressed, this, [this]() { Q_EMIT this->onGestureStarted(); });
				QObject::connect(this->slider_, &QSlider::sliderReleased, this, [this]() { Q_EMIT this->onGestureFinished(); });
				QObject::connect(this->slider_, &QSlider::sliderMoved, this, [this](int position) {
					double number = this->minimum_ + (this->maximum_ - this->minimum_) * position / SLIDER_STEPS;
					if (this->integer_)
						number = std::round(number);

					this->fields_[0]->setValue(number);
					this->commit(0, number);
				});
			} else {
				line->addWidget(field, 1);
			}

			const size_t index = this->fields_.size();
			this->fields_.push_back(field);
			QObject::connect(field, &NumberField::onCommitted, this, [this, index](double number) { this->commit(index, number); });
		}

		layout->addLayout(line);
	}
}

void ui::NumbersEditor::setValue(const editor::PropertyValue& value) {
	this->value_ = value;
	this->value_.numbers.resize(this->count_, 0.0);

	for (size_t index = 0; index < this->count_; ++index)
		this->fields_[index]->setValue(this->value_.numbers[index]);

	this->updateSlider();
}

// Not while the user holds the slider: the value coming back from the document must not pull it from under the mouse.
void ui::NumbersEditor::updateSlider() {
	if (!this->slider_ || this->slider_->isSliderDown() || this->value_.numbers.empty())
		return;

	const double span = std::max(this->maximum_ - this->minimum_, 1e-9);
	const double fraction = std::clamp((this->value_.numbers[0] - this->minimum_) / span, 0.0, 1.0);
	const QSignalBlocker blocker(this->slider_);
	this->slider_->setValue(static_cast<int>(std::lround(fraction * SLIDER_STEPS)));
}

void ui::NumbersEditor::setRange(double minimum, double maximum) {
	this->minimum_ = minimum;
	this->maximum_ = std::max(maximum, minimum);
	this->updateSlider();
}

void ui::NumbersEditor::commit(size_t index, double number) {
	editor::PropertyValue value = this->value_;
	value.hasValue = true;
	value.numbers.resize(this->count_, 0.0);
	value.numbers[index] = number;

	this->value_ = value;
	Q_EMIT this->onCommitted(value);
}
