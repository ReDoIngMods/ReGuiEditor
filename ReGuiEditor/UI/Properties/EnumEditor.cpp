#include "EnumEditor.hpp"

#include <UI/Widgets/Scale.hpp>

#include <QtCore/QEvent>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>

ui::EnumEditor::EnumEditor(const std::vector<std::string>& options, QWidget* parent) : PropertyEditor(parent) {
	this->combo_ = new QComboBox(this);
	fixHeight(this->combo_, LINE_HEIGHT);
	this->combo_->setObjectName("PropertyInput");
	this->combo_->setFocusPolicy(Qt::StrongFocus);
	this->combo_->installEventFilter(this);

	for (const std::string& option : options)
		this->combo_->addItem(QString::fromStdString(option));

	auto* layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setAlignment(Qt::AlignVCenter);
	layout->addWidget(this->combo_);

	// activated only fires for user input, so setValue stays silent.
	QObject::connect(this->combo_, &QComboBox::activated, this, [this](int index) -> void {
		editor::PropertyValue value;
		value.hasValue = true;
		value.text = this->combo_->itemText(index).toStdString();
		Q_EMIT this->onCommitted(value);
	});
}

void ui::EnumEditor::setValue(const editor::PropertyValue& value) {
	const QString text = QString::fromStdString(value.text);

	int index = this->combo_->findText(text);
	if (index < 0) {
		this->combo_->addItem(text);
		index = this->combo_->count() - 1;
	}

	this->combo_->setCurrentIndex(index);
}

// A wheel turn that scrolls the panel must not change the value under the pointer.
bool ui::EnumEditor::eventFilter(QObject* watched, QEvent* event) {
	if (watched == this->combo_ && event->type() == QEvent::Wheel && !this->combo_->hasFocus()) {
		event->ignore();
		return true;
	}

	return PropertyEditor::eventFilter(watched, event);
}
