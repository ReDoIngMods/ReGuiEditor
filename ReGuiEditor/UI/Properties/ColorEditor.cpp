#include "ColorEditor.hpp"

#include <UI/Widgets/ColorPickerDialog.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QPushButton>

#include <algorithm>

ui::ColorEditor::ColorEditor(IconCache& icons, const QString& name, QWidget* parent) : PropertyEditor(parent), icons_(icons), name_(name) {
	this->button_ = new QPushButton(this);
	fixSize(this->button_, SPACE_4, SPACE_4);
	this->button_->setObjectName("PropertyColorSwatch");
	this->button_->setCursor(Qt::PointingHandCursor);

	this->text_ = new QPushButton(this);
	this->text_->setFlat(true);
	fixHeight(this->text_, LINE_HEIGHT);
	this->text_->setCursor(Qt::PointingHandCursor);
	this->text_->setObjectName("PropertyColorText");
	this->text_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

	auto* layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(SPACE_2);
	layout->setAlignment(Qt::AlignVCenter);
	layout->addWidget(this->button_);
	layout->addWidget(this->text_, 1);

	QObject::connect(this->button_, &QPushButton::clicked, this, [this] { this->openDialog(); });
	QObject::connect(this->text_, &QPushButton::clicked, this, [this] { this->openDialog(); });
	this->showColor();
}

void ui::ColorEditor::setValue(const editor::PropertyValue& value) {
	this->value_ = value;
	this->value_.numbers.resize(4, 1.0);
	this->showColor();
}

QColor ui::ColorEditor::color() const {
	const auto channel = [this](size_t index) { return static_cast<float>(std::clamp(this->value_.numbers[index], 0.0, 1.0)); };
	return QColor::fromRgbF(channel(0), channel(1), channel(2), channel(3));
}

void ui::ColorEditor::showColor() {
	if (this->value_.numbers.size() < 4)
		this->value_.numbers.resize(4, 1.0);

	const QColor color = this->color();

	this->text_->setText(QString("[%1, %2, %3]").arg(color.red()).arg(color.green()).arg(color.blue()));
	this->button_->setStyleSheet(QString("QPushButton { background-color: rgba(%1, %2, %3, %4); }")
		.arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha()));
}

void ui::ColorEditor::openDialog() {
	const std::optional<QColor> color = ColorPickerDialog::pick(this->window(), this->icons_, this->color(), QString("Pick %1").arg(this->name_));
	if (!color)
		return;

	editor::PropertyValue value = this->value_;
	value.hasValue = true;
	value.numbers = { color->redF(), color->greenF(), color->blueF(), color->alphaF() };

	this->value_ = value;
	this->showColor();

	Q_EMIT this->onCommitted(value);
}
