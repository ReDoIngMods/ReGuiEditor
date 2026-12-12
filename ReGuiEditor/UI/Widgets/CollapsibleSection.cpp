#include "CollapsibleSection.hpp"

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtGui/QColor>
#include <QtGui/QIcon>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

ui::CollapsibleSection::CollapsibleSection(const QString& title, IconCache& icons, QWidget* parent) : QWidget(parent), icons_(icons) {
	this->header_ = new QToolButton(this);
	this->header_->setText(title);
	this->header_->setCheckable(true);
	this->header_->setChecked(true);
	this->header_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	this->header_->setAutoRaise(false);
	this->header_->setIconSize(QSize(CHEVRON_SIZE, CHEVRON_SIZE));
	fixHeight(this->header_, CONTROL_HEIGHT + SPACE_1);
	this->header_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	this->header_->setObjectName("SectionHeader");

	const QColor tint(0x8B, 0x8F, 0x96);
	const QIcon openIcon = icons.icon("$RGE_DATA/Icons/fluent/chevron-down.svg", CHEVRON_SIZE, tint);
	const QIcon closedIcon = icons.icon("$RGE_DATA/Icons/fluent/chevron-right.svg", CHEVRON_SIZE, tint);
	this->header_->setIcon(openIcon);

	this->body_ = new QWidget(this);

	auto* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(this->header_);
	layout->addWidget(this->body_);

	QObject::connect(this->header_, &QToolButton::toggled, this, [this, openIcon, closedIcon](bool open) {
		this->header_->setIcon(open ? openIcon : closedIcon);
		this->body_->setVisible(open);

		Q_EMIT this->onToggled(open);
	});
}

void ui::CollapsibleSection::setHeaderToolTip(const QString& text) {
	this->header_->setToolTip(text);
}
