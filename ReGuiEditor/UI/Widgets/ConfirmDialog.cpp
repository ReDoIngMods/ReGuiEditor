#include "ConfirmDialog.hpp"

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Workbench/Theme.hpp>

#include <QtGui/QColor>
#include <QtGui/QIcon>
#include <QtGui/QPixmap>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

ui::ConfirmDialog::ConfirmDialog(QWidget* parent, IconCache& icons, const QString& title, const QString& message, const std::string& iconPath, const std::vector<ConfirmButton>& buttons)
	: FramelessDialog(parent, icons) {
	this->setWindowTitle(title);
	this->setModal(true);
	fixWidth(this, DIALOG_WIDTH);

	QLabel* text = new QLabel(message, this);
	text->setObjectName(QStringLiteral("ConfirmMessage"));
	text->setWordWrap(true);

	QLabel* icon = new QLabel(this);
	icon->setPixmap(icons.icon(iconPath, px(ICON_SIZE), QColor(ThemeSupport::ACCENT)).pixmap(px(ICON_SIZE), px(ICON_SIZE)));

	QWidget* content = new QWidget(this);
	QHBoxLayout* contentLayout = new QHBoxLayout(content);
	contentLayout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_4);
	contentLayout->setSpacing(SPACE_4);
	contentLayout->addWidget(icon, 0, Qt::AlignVCenter);
	contentLayout->addWidget(text, 1);

	QWidget* footer = new QWidget(this);
	footer->setObjectName(QStringLiteral("ConfirmFooter"));
	footer->setAttribute(Qt::WA_StyledBackground, true);

	QHBoxLayout* footerLayout = new QHBoxLayout(footer);
	footerLayout->setContentsMargins(SPACE_2, SPACE_2, SPACE_2, SPACE_2);
	footerLayout->setSpacing(SPACE_2);
	footerLayout->addStretch(1);

	for (size_t index = 0; index < buttons.size(); ++index) {
		QPushButton* button = new QPushButton(buttons[index].text, this);
		button->setAutoDefault(buttons[index].isDefault);
		button->setDefault(buttons[index].isDefault);
		fixSize(button, BUTTON_WIDTH, CONTROL_HEIGHT);

		QObject::connect(button, &QPushButton::clicked, this, [this, index]() -> void {
			this->answer_ = static_cast<int>(index);
			this->accept();
		});

		footerLayout->addWidget(button);
	}

	QVBoxLayout* layout = new QVBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(content, 1);
	layout->addWidget(footer);
}

int ui::ConfirmDialog::ask(QWidget* parent, IconCache& icons, const QString& title, const QString& message, const std::string& iconPath, const std::vector<ConfirmButton>& buttons) {
	ConfirmDialog dialog(parent, icons, title, message, iconPath, buttons);
	(void)dialog.exec();
	return dialog.answer_;
}
