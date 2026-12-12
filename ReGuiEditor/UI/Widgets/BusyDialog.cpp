#include "BusyDialog.hpp"

#include <UI/Widgets/BusySpinner.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtGui/QFontMetrics>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QVBoxLayout>

void ui::BusyDialog::reject() {}

ui::BusyDialog::BusyDialog(QWidget* parent, const QString& message) : DimmedDialog(parent, Qt::Dialog | Qt::FramelessWindowHint) {
	this->setObjectName("BusyCard");
	this->setModal(true);
	fixWidth(this, DIALOG_WIDTH);

	QLabel* title = new QLabel(message, this);
	title->setObjectName("BusyTitle");

	this->detail_ = new QLabel(this);
	this->detail_->setObjectName("BusyDetail");

	QVBoxLayout* text = new QVBoxLayout();
	text->setContentsMargins(0, 0, 0, 0);
	text->setSpacing(SPACE_1);
	text->addWidget(title);
	text->addWidget(this->detail_);

	QHBoxLayout* layout = new QHBoxLayout(this);
	layout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_4);
	layout->setSpacing(SPACE_4);
	layout->addWidget(new BusySpinner(this));
	layout->addLayout(text, 1);
}

void ui::BusyDialog::setDetail(const QString& text) {
	const QFontMetrics metrics(this->detail_->font());
	this->detail_->setText(metrics.elidedText(text, Qt::ElideMiddle, px(DIALOG_WIDTH) - 2 * SPACE_4 - px(BusySpinner::SIZE) - SPACE_4));
}

void ui::BusyDialog::finish() {
	this->done(QDialog::Accepted);
}
