#include "BooleanEditor.hpp"

#include <QtWidgets/QCheckBox>
#include <QtWidgets/QHBoxLayout>

ui::BooleanEditor::BooleanEditor(QWidget* parent) : PropertyEditor(parent) {
	this->check_ = new QCheckBox(this);

	auto* layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setAlignment(Qt::AlignVCenter);
	layout->addWidget(this->check_);
	layout->addStretch(1);

	// clicked only fires for user input, so setValue stays silent.
	QObject::connect(this->check_, &QCheckBox::clicked, this, [this](bool checked) {
		editor::PropertyValue value;
		value.hasValue = true;
		value.boolean = checked;
		Q_EMIT this->onCommitted(value);
	});
}

void ui::BooleanEditor::setValue(const editor::PropertyValue& value) {
	this->check_->setChecked(value.boolean);
}
