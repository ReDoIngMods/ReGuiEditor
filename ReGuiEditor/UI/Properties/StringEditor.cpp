#include "StringEditor.hpp"

#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/SelectAllOnFocus.hpp>

#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLineEdit>

ui::StringEditor::StringEditor(QWidget* parent) : PropertyEditor(parent) {
	this->edit_ = new QLineEdit(this);
	fixHeight(this->edit_, LINE_HEIGHT);
	this->edit_->setObjectName("PropertyInput");
	SelectAllOnFocus::install(this->edit_);

	auto* layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setAlignment(Qt::AlignVCenter);
	layout->addWidget(this->edit_);

	QObject::connect(this->edit_, &QLineEdit::textEdited, this, [this] { this->edited_ = true; });
	QObject::connect(this->edit_, &QLineEdit::editingFinished, this, [this] {
		if (!this->edited_)
			return;

		this->edited_ = false;

		editor::PropertyValue value;
		value.hasValue = true;
		value.text = this->edit_->text().toStdString();
		Q_EMIT this->onCommitted(value);
	});
}

void ui::StringEditor::setValue(const editor::PropertyValue& value) {
	this->edited_ = false;

	const QString text = QString::fromStdString(value.text);
	if (this->edit_->text() != text)
		this->edit_->setText(text);
}
