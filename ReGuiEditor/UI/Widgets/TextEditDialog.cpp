#include "TextEditDialog.hpp"

#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtGui/QFontMetrics>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

ui::TextEditDialog::TextEditDialog(QWidget* parent, IconCache& icons, const QString& title, const std::string& text)
	: FramelessDialog(parent, icons) {
	this->setWindowTitle(title);
	this->setModal(true);
	fixWidth(this, DIALOG_WIDTH);

	this->text_ = new QPlainTextEdit(this);
	this->text_->setObjectName(QStringLiteral("JsonEditText"));
	this->text_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
	this->text_->ensurePolished();

	const QFontMetrics metrics(this->text_->font());
	this->text_->setTabStopDistance(metrics.horizontalAdvance(QLatin1Char(' ')) * TAB_SPACES);
	this->text_->setMinimumHeight(metrics.lineSpacing() * VISIBLE_LINES + px(SPACE_4));
	this->text_->setPlainText(QString::fromStdString(text));

	QWidget* content = new QWidget(this);
	QVBoxLayout* contentLayout = new QVBoxLayout(content);
	contentLayout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_2);
	contentLayout->addWidget(this->text_, 1);

	QWidget* footer = new QWidget(this);
	footer->setObjectName(QStringLiteral("ConfirmFooter"));
	footer->setAttribute(Qt::WA_StyledBackground, true);

	QHBoxLayout* footerLayout = new QHBoxLayout(footer);
	footerLayout->setContentsMargins(SPACE_2, SPACE_2, SPACE_2, SPACE_2);
	footerLayout->setSpacing(SPACE_2);
	footerLayout->addStretch(1);

	QPushButton* save = new QPushButton(QStringLiteral("Save"), this);
	save->setAutoDefault(false);
	fixSize(save, BUTTON_WIDTH, CONTROL_HEIGHT);
	footerLayout->addWidget(save);

	QPushButton* cancel = new QPushButton(QStringLiteral("Cancel"), this);
	cancel->setAutoDefault(false);
	fixSize(cancel, BUTTON_WIDTH, CONTROL_HEIGHT);
	footerLayout->addWidget(cancel);

	QVBoxLayout* layout = new QVBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(content, 1);
	layout->addWidget(footer);

	QObject::connect(save, &QPushButton::clicked, this, [this]() -> void {
		this->result_ = this->text_->toPlainText().toStdString();
		this->accept();
	});
	QObject::connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
}

std::optional<std::string> ui::TextEditDialog::edit(QWidget* parent, IconCache& icons, const QString& title, const std::string& text) {
	TextEditDialog dialog(parent, icons, title, text);
	static_cast<void>(dialog.exec());
	return dialog.result_;
}
