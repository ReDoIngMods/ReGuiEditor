#include "ProtectedFilesWarning.hpp"

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>
#include <UI/Workbench/Theme.hpp>

#include <QtCore/QTimer>
#include <QtGui/QColor>
#include <QtGui/QKeyEvent>
#include <QtGui/QPainter>
#include <QtGui/QPen>
#include <QtGui/QPixmap>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>

void ui::CountdownButton::setProgress(int percent) {
	this->progress_ = std::clamp(percent, 0, 100);
	this->update();
}

void ui::CountdownButton::paintEvent(QPaintEvent* event) {
	QPushButton::paintEvent(event);

	// A ring on the left: grey track, red arc from the top that grows with the progress, a tick once it is full.
	const int size = px(CONTROL_HEIGHT) - px(SPACE_2) * 2;
	const QRectF ring(px(SPACE_2) + 2, (this->height() - size) / 2.0, size, size);

	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);

	QPen track(QColor(0x4A, 0x4E, 0x56), 3);
	painter.setPen(track);
	painter.drawEllipse(ring);

	QPen arc(QColor(ThemeSupport::ACCENT), 3);
	arc.setCapStyle(Qt::RoundCap);
	painter.setPen(arc);
	painter.drawArc(ring, 90 * 16, -static_cast<int>(this->progress_ * 3.6 * 16.0));
}

ui::ProtectedFilesWarning::ProtectedFilesWarning(IconCache& icons, const std::vector<platform::ProtectedFileViolation>& violations) : FramelessDialog(nullptr, icons, false) {
	this->setWindowTitle("Protected files were changed - ReGui Layout Editor");
	this->setModal(true);
	this->setWindowFlag(Qt::WindowStaysOnTopHint, true);
	fixWidth(this, WINDOW_WIDTH);

	auto* icon = new QLabel(this);
	icon->setPixmap(icons.icon("$RGE_DATA/Icons/status-warning.svg", px(48), QColor(ThemeSupport::ACCENT)).pixmap(px(48), px(48)));

	auto* headline = new QLabel(this);
	headline->setWordWrap(true);
	headline->setTextFormat(Qt::RichText);
	headline->setText(
		"<p style='font-size:18px'><b>Protected files were changed</b></p>"
		"<p>These files are checked when the editor starts, and they do not match this version of the editor. They are not meant to be edited. "
		"If you did not change them yourself, <b>reinstall the editor from its official source</b>.</p>");

	auto* top = new QHBoxLayout();
	top->setSpacing(SPACE_4);
	top->addWidget(icon, 0, Qt::AlignTop);
	top->addWidget(headline, 1);

	auto* table = new QTableWidget(static_cast<int>(violations.size()), 2, this);
	table->setAlternatingRowColors(true);
	table->setHorizontalHeaderLabels({ "File", "Why a change is unsafe" });
	table->verticalHeader()->setVisible(false);
	table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	table->setSelectionMode(QAbstractItemView::NoSelection);
	table->setWordWrap(true);
	table->setTextElideMode(Qt::ElideNone);
	table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
	table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
	table->horizontalHeader()->setStretchLastSection(true);
	table->setColumnWidth(0, px(250));

	for (int row = 0; row < static_cast<int>(violations.size()); ++row) {
		const platform::ProtectedFileViolation& violation = violations[static_cast<size_t>(row)];

		const QString found = violation.actualHash.empty() ? QString("the file could not be read") : QString::fromStdString(violation.actualHash);
		auto* file = new QTableWidgetItem(QString::fromStdString(violation.path));
		file->setToolTip(QString("Expected: %1\nFound: %2").arg(QString::fromStdString(violation.expectedHash), found));
		table->setItem(row, 0, file);
		table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(violation.reason)));
	}

	// The rows are as tall as their text, and the table as tall as its rows up to a limit.
	table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	table->setMaximumHeight(px(TABLE_MAX_HEIGHT));

	// Once the columns have their width the rows know their height, and the table shrinks to them.
	QTimer::singleShot(0, table, [this, table]() -> void {
		int height = table->horizontalHeader()->height() + 2;
		for (int row = 0; row < table->rowCount(); ++row)
			height += table->rowHeight(row);

		table->setFixedHeight(std::min(height, px(TABLE_MAX_HEIGHT)));
		this->layout()->activate();
		this->resize(this->width(), this->minimumSizeHint().height());
	});

	auto* exitButton = new QPushButton("Exit (recommended)", this);
	exitButton->setDefault(true);
	fixSize(exitButton, 200, CONTROL_HEIGHT);
	QObject::connect(exitButton, &QPushButton::clicked, this, &QDialog::reject);

	this->acknowledge_ = new CountdownButton("I acknowledge the danger", this);
	this->acknowledge_->setEnabled(false);
	this->acknowledge_->setStyleSheet("padding-left: 28px;"); // Room for the ring.
	this->acknowledge_->setAutoDefault(false);
	fixSize(this->acknowledge_, 240, CONTROL_HEIGHT);
	QObject::connect(this->acknowledge_, &QPushButton::clicked, this, &QDialog::accept);

	auto* footer = new QWidget(this);
	footer->setObjectName(QStringLiteral("ConfirmFooter"));
	footer->setAttribute(Qt::WA_StyledBackground, true);

	auto* buttons = new QHBoxLayout(footer);
	buttons->setContentsMargins(SPACE_2, SPACE_2, SPACE_2, SPACE_2);
	buttons->setSpacing(SPACE_2);
	buttons->addWidget(exitButton);
	buttons->addStretch(1);
	buttons->addWidget(this->acknowledge_);

	auto* content = new QWidget(this);
	content->setObjectName(QStringLiteral("ProtectedFilesBody"));
	content->setAttribute(Qt::WA_StyledBackground, true);
	auto* contentLayout = new QVBoxLayout(content);
	contentLayout->setContentsMargins(SPACE_4, SPACE_4, SPACE_4, SPACE_4);
	contentLayout->setSpacing(SPACE_3);
	contentLayout->addLayout(top);
	contentLayout->addWidget(table);

	auto* layout = new QVBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(content, 1);
	layout->addWidget(footer);

	this->timer_ = new QTimer(this);
	this->timer_->setInterval(TICK_MILLISECONDS);
	QObject::connect(this->timer_, &QTimer::timeout, this, [this]() -> void { this->tick(); });
	this->clock_.start();
	this->timer_->start();
}

void ui::ProtectedFilesWarning::tick() {
	const int percent = static_cast<int>(std::min<qint64>(100, this->clock_.elapsed() * 100 / WAIT_MILLISECONDS));
	this->acknowledge_->setProgress(percent);

	if (percent >= 100) {
		this->timer_->stop();
		this->acknowledge_->setEnabled(true);
	}
}

void ui::ProtectedFilesWarning::keyPressEvent(QKeyEvent* event) {
	// Enter and Escape only ever mean "exit"; accepting the danger takes a deliberate click.
	if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Escape) {
		this->reject();
		return;
	}

	FramelessDialog::keyPressEvent(event);
}

bool ui::ProtectedFilesWarning::confirm(IconCache& icons, const std::vector<platform::ProtectedFileViolation>& violations) {
	ProtectedFilesWarning window(icons, violations);
	return window.exec() == QDialog::Accepted;
}
