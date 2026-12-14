#include "EnvironmentWarning.hpp"

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QTimer>
#include <QtGui/QColor>
#include <QtGui/QKeyEvent>
#include <QtGui/QPainter>
#include <QtGui/QPen>
#include <QtGui/QPixmap>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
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

	QPen track(QColor(0x5A, 0x1E, 0x1E), 3);
	painter.setPen(track);
	painter.drawEllipse(ring);

	QPen arc(this->isEnabled() ? QColor(0xFF, 0xFF, 0xFF) : QColor(0xFF, 0x5C, 0x4D), 3);
	arc.setCapStyle(Qt::RoundCap);
	painter.setPen(arc);
	painter.drawArc(ring, 90 * 16, -static_cast<int>(this->progress_ * 3.6 * 16.0));
}

ui::EnvironmentWarning::EnvironmentWarning(IconCache& icons, const std::string& path, const std::string& expectedHash, const std::string& actualHash) : FramelessDialog(nullptr, icons, false) {
	this->setWindowTitle("SECURITY WARNING - ReGui Layout Editor");
	this->setModal(true);
	this->setWindowFlag(Qt::WindowStaysOnTopHint, true);
	fixWidth(this, WINDOW_WIDTH);
	this->body()->setObjectName("EnvironmentWarning");
	this->body()->setAttribute(Qt::WA_StyledBackground, true);

	this->body()->setStyleSheet(
		"#EnvironmentWarning { background: #1A0B0B; }"
		"#EnvironmentWarning QLabel { color: #F3DADA; }"
		"#WarningBanner { background: #B3261E; color: white; font-weight: 800; font-size: 20px; padding: 10px; letter-spacing: 1px; }"
		"#WarningHash { font-family: Consolas, 'Cascadia Mono', monospace; background: #2A1212; border: 1px solid #5A1E1E; padding: 6px; color: #FFB4A8; }"
		"#WarningExit { background: #2E7D32; color: white; border: 0; border-radius: 3px; font-weight: 700; padding: 0 16px; }"
		"#WarningExit:hover { background: #388E3C; }"
		"#WarningAcknowledge { background: #7A1A14; color: white; border: 1px solid #FF5C4D; border-radius: 3px; padding: 0 16px 0 40px; }"
		"#WarningAcknowledge:hover:enabled { background: #B3261E; }"
		"#WarningAcknowledge:disabled { background: #2A1212; color: #8F6B67; border-color: #5A1E1E; }");

	auto* banner = new QLabel("SECURITY WARNING", this);
	banner->setObjectName("WarningBanner");
	banner->setAlignment(Qt::AlignCenter);

	auto* icon = new QLabel(this);
	icon->setPixmap(icons.icon("$RGE_DATA/Icons/status-warning.svg", px(64), QColor(0xFF, 0x5C, 0x4D)).pixmap(px(64), px(64)));

	auto* message = new QLabel(this);
	message->setWordWrap(true);
	message->setTextFormat(Qt::RichText);
	message->setText(
		"<p style='font-size:16px'><b>The file that decides what scripts may do on your computer has been changed.</b></p>"
		"<p>This file is checked every time the editor starts. It does <b>not</b> match the one this editor was built with.</p>"
		"<p>Nobody legitimate will ask you to change it. If you did not edit it yourself, <b>someone may be trying to run malware on your computer</b>: "
		"scripts could read and delete your files, steal your accounts or install other software.</p>"
		"<p><b>Close the editor now and get a fresh copy of it from its official source.</b></p>");

	auto* top = new QHBoxLayout();
	top->setSpacing(SPACE_4);
	top->addWidget(icon, 0, Qt::AlignTop);
	top->addWidget(message, 1);

	const auto makeHash = [this](const QString& title, const std::string& value) -> QLabel* {
		auto* label = new QLabel(QString("%1<br>%2").arg(title, value.empty() ? QString("(the file could not be read)") : QString::fromStdString(value)), this);
		label->setObjectName("WarningHash");
		label->setTextInteractionFlags(Qt::TextSelectableByMouse);
		return label;
	};

	auto* details = new QLabel(QString("File: <b>%1</b>").arg(QString::fromStdString(path)), this);

	auto* exitButton = new QPushButton("Exit (recommended)", this);
	exitButton->setObjectName("WarningExit");
	exitButton->setDefault(true);
	fixSize(exitButton, 200, CONTROL_HEIGHT + SPACE_2);
	QObject::connect(exitButton, &QPushButton::clicked, this, &QDialog::reject);

	this->acknowledge_ = new CountdownButton("I acknowledge the danger", this);
	this->acknowledge_->setObjectName("WarningAcknowledge");
	this->acknowledge_->setEnabled(false);
	this->acknowledge_->setAutoDefault(false);
	fixSize(this->acknowledge_, 240, CONTROL_HEIGHT + SPACE_2);
	QObject::connect(this->acknowledge_, &QPushButton::clicked, this, &QDialog::accept);

	auto* buttons = new QHBoxLayout();
	buttons->setSpacing(SPACE_3);
	buttons->addWidget(exitButton);
	buttons->addStretch(1);
	buttons->addWidget(this->acknowledge_);

	auto* content = new QVBoxLayout();
	content->setContentsMargins((SPACE_4 + SPACE_2), SPACE_4, (SPACE_4 + SPACE_2), (SPACE_4 + SPACE_2));
	content->setSpacing(SPACE_3);
	content->addLayout(top);
	content->addWidget(details);
	content->addWidget(makeHash("Expected hash (SHA-256):", expectedHash));
	content->addWidget(makeHash("Hash of the file now:", actualHash));
	content->addLayout(buttons);

	auto* layout = new QVBoxLayout(this->body());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addWidget(banner);
	layout->addLayout(content);

	this->timer_ = new QTimer(this);
	this->timer_->setInterval(TICK_MILLISECONDS);
	QObject::connect(this->timer_, &QTimer::timeout, this, [this]() -> void { this->tick(); });
	this->clock_.start();
	this->timer_->start();
}

void ui::EnvironmentWarning::tick() {
	const int percent = static_cast<int>(std::min<qint64>(100, this->clock_.elapsed() * 100 / WAIT_MILLISECONDS));
	this->acknowledge_->setProgress(percent);

	if (percent >= 100) {
		this->timer_->stop();
		this->acknowledge_->setEnabled(true);
	}
}

void ui::EnvironmentWarning::keyPressEvent(QKeyEvent* event) {
	// Enter and Escape only ever mean "exit"; accepting the danger takes a deliberate click.
	if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Escape) {
		this->reject();
		return;
	}

	FramelessDialog::keyPressEvent(event);
}

bool ui::EnvironmentWarning::confirm(IconCache& icons, const std::string& path, const std::string& expectedHash, const std::string& actualHash) {
	EnvironmentWarning window(icons, path, expectedHash, actualHash);
	return window.exec() == QDialog::Accepted;
}
