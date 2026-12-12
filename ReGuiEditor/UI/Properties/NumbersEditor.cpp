#include "NumbersEditor.hpp"

#include <UI/Widgets/NumberField.hpp>

#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QVBoxLayout>

QLabel* ui::NumbersEditor::makeAxisTag(const QString& letter, QWidget* parent) {
	auto* tag = new QLabel(letter, parent);
	tag->setObjectName("PropertyAxis");
	tag->setProperty("axis", letter.toLower());
	return tag;
}

ui::NumbersEditor::NumbersEditor(size_t rows, size_t columns, bool integer, std::vector<QString> columnTags, QWidget* parent) : PropertyEditor(parent), count_(rows * columns) {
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
			line->addWidget(field, 1);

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
}

void ui::NumbersEditor::commit(size_t index, double number) {
	editor::PropertyValue value = this->value_;
	value.hasValue = true;
	value.numbers.resize(this->count_, 0.0);
	value.numbers[index] = number;

	this->value_ = value;
	Q_EMIT this->onCommitted(value);
}
