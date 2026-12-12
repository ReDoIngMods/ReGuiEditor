#include "FramelessDialog.hpp"

#include <UI/Widgets/TitleBar.hpp>
#include <UI/Widgets/WindowResizer.hpp>

#include <QtWidgets/QVBoxLayout>

ui::FramelessDialog::FramelessDialog(QWidget* parent, IconCache& icons, bool dimsParent) : DimmedDialog(parent, Qt::Dialog | Qt::FramelessWindowHint, dimsParent) {
	// The 1 px margin shows the dialog's background as a border around the title bar and body.
	this->setObjectName("FramelessDialog");

	TitleBarOptions options;
	options.hasMenu = false;
	options.canMinimize = false;
	options.canMaximize = false;

	this->body_ = new QWidget(this);

	QVBoxLayout* layout = new QVBoxLayout(this);
	layout->setContentsMargins(1, 1, 1, 1);
	layout->setSpacing(0);
	layout->addWidget(new TitleBar(*this, icons, options));
	layout->addWidget(this->body_, 1);

	new WindowResizer(*this);
}
