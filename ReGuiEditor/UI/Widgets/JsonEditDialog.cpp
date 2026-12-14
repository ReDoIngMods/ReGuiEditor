#include "JsonEditDialog.hpp"

#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <Base/Json/JSONValue.hpp>

#include <QtGui/QFontMetrics>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

ui::JsonEditDialog::JsonEditDialog(QWidget* parent, IconCache& icons, const QString& title, const std::string& json)
	: FramelessDialog(parent, icons) {
	this->setWindowTitle(title);
	this->setModal(true);
	fixWidth(this, DIALOG_WIDTH);

	std::string shown = json;
	base::JSONValue parsed;
	if (base::JSONValue::parse(json, parsed))
		shown = parsed.dump(true, '\t');

	this->text_ = new QPlainTextEdit(this);
	this->text_->setObjectName(QStringLiteral("JsonEditText"));
	this->text_->setLineWrapMode(QPlainTextEdit::NoWrap);
	this->text_->ensurePolished();

	const QFontMetrics metrics(this->text_->font());
	this->text_->setTabStopDistance(metrics.horizontalAdvance(QLatin1Char(' ')) * TAB_SPACES);
	this->text_->setMinimumHeight(metrics.lineSpacing() * VISIBLE_LINES + px(SPACE_4));
	this->text_->setPlainText(QString::fromStdString(shown));

	this->error_ = new QLabel(this);
	this->error_->setObjectName(QStringLiteral("JsonEditError"));
	this->error_->setWordWrap(true);
	this->error_->setMinimumHeight(metrics.lineSpacing());

	QWidget* content = new QWidget(this);
	QVBoxLayout* contentLayout = new QVBoxLayout(content);
	contentLayout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_2);
	contentLayout->setSpacing(SPACE_2);
	contentLayout->addWidget(this->text_, 1);
	contentLayout->addWidget(this->error_);

	QWidget* footer = new QWidget(this);
	footer->setObjectName(QStringLiteral("ConfirmFooter"));
	footer->setAttribute(Qt::WA_StyledBackground, true);

	QHBoxLayout* footerLayout = new QHBoxLayout(footer);
	footerLayout->setContentsMargins(SPACE_2, SPACE_2, SPACE_2, SPACE_2);
	footerLayout->setSpacing(SPACE_2);
	footerLayout->addStretch(1);

	this->save_ = new QPushButton(QStringLiteral("Save"), this);
	this->save_->setAutoDefault(false);
	fixSize(this->save_, BUTTON_WIDTH, CONTROL_HEIGHT);
	footerLayout->addWidget(this->save_);

	QPushButton* cancel = new QPushButton(QStringLiteral("Cancel"), this);
	cancel->setAutoDefault(false);
	fixSize(cancel, BUTTON_WIDTH, CONTROL_HEIGHT);
	footerLayout->addWidget(cancel);

	QVBoxLayout* layout = new QVBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(content, 1);
	layout->addWidget(footer);

	QObject::connect(this->text_, &QPlainTextEdit::textChanged, this, [this]() -> void { static_cast<void>(this->validate()); });
	QObject::connect(this->save_, &QPushButton::clicked, this, [this]() -> void {
		this->result_ = this->validate();
		if (this->result_)
			this->accept();
	});
	QObject::connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

	static_cast<void>(this->validate());
}

std::optional<std::string> ui::JsonEditDialog::validate() {
	base::JSONValue parsed;
	const base::JSONParserResult result = base::JSONValue::parse(this->text_->toPlainText().toStdString(), parsed);

	std::optional<std::string> compact;
	QString message;
	if (!result)
		message = QString::fromStdString(result.createErrorMessage());
	else if (!parsed.isType(base::JSONType::Object) && !parsed.isType(base::JSONType::Array))
		message = QStringLiteral("The value must be a JSON object or array.");
	else
		compact = parsed.dump();

	this->error_->setText(message);
	this->save_->setEnabled(compact.has_value());
	return compact;
}

std::optional<std::string> ui::JsonEditDialog::edit(QWidget* parent, IconCache& icons, const QString& title, const std::string& json) {
	JsonEditDialog dialog(parent, icons, title, json);
	static_cast<void>(dialog.exec());
	return dialog.result_;
}
