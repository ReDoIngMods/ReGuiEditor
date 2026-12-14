#include "ObjectEditor.hpp"

#include <UI/Widgets/JsonEditDialog.hpp>
#include <UI/Widgets/Scale.hpp>

#include <Base/Json/JSONValue.hpp>

#include <QtGui/QFontMetrics>
#include <QtGui/QResizeEvent>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>

ui::ObjectEditor::ObjectEditor(IconCache& icons, const std::string& name, QWidget* parent) : PropertyEditor(parent), icons_(icons), name_(name) {
	this->label_ = new QLabel(this);
	this->label_->setObjectName("PropertyDim");
	this->label_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

	// No focus, so that the panel may refresh the value once the dialog is closed.
	this->button_ = new QPushButton(QStringLiteral("Edit\u2026"), this);
	this->button_->setObjectName("PropertyColorText");
	this->button_->setFlat(true);
	this->button_->setCursor(Qt::PointingHandCursor);
	this->button_->setFocusPolicy(Qt::NoFocus);
	fixHeight(this->button_, LINE_HEIGHT);

	auto* layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setAlignment(Qt::AlignVCenter);
	layout->addWidget(this->label_, 1);
	layout->addWidget(this->button_);

	QObject::connect(this->button_, &QPushButton::clicked, this, [this]() -> void {
		const std::optional<std::string> edited = JsonEditDialog::edit(this->window(), this->icons_, QString::fromStdString("Edit " + this->name_), this->json_);
		if (!edited)
			return;

		editor::PropertyValue value;
		value.hasValue = true;
		value.text = *edited;
		Q_EMIT this->onCommitted(value);
	});
}

void ui::ObjectEditor::setValue(const editor::PropertyValue& value) {
	this->json_ = value.text;

	std::string tooltip = value.text;
	base::JSONValue parsed;
	if (base::JSONValue::parse(value.text, parsed))
		tooltip = parsed.dump(true, '\t');

	this->label_->setToolTip(QString::fromStdString(tooltip));
	this->updateLabel();
}

void ui::ObjectEditor::updateLabel() {
	const QFontMetrics metrics(this->label_->font());
	this->label_->setText(metrics.elidedText(QString::fromStdString(this->json_), Qt::ElideRight, this->label_->width()));
}

void ui::ObjectEditor::resizeEvent(QResizeEvent* event) {
	PropertyEditor::resizeEvent(event);
	this->updateLabel();
}
