#include "SplashWindow.hpp"

#include "Theme.hpp"

#include <QtCore/QPointF>
#include <QtCore/QRect>
#include <QtCore/QRectF>
#include <QtCore/QSizeF>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QGuiApplication>
#include <QtGui/QLinearGradient>
#include <QtGui/QPainter>
#include <QtGui/QScreen>

#include <algorithm>

void ui::SplashWindow::paintEvent(QPaintEvent*) {
	QPainter painter(this);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	painter.setRenderHint(QPainter::TextAntialiasing);

	const QRect bounds = this->rect();

	QLinearGradient background(0, 0, 0, bounds.height());
	background.setColorAt(0.0, QColor(0x2B, 0x2D, 0x31));
	background.setColorAt(1.0, QColor(0x16, 0x17, 0x1A));
	painter.fillRect(bounds, background);

	const QSizeF logoSize = QSizeF(this->logo_.size()) / this->logo_.devicePixelRatio();
	const QPointF logoOrigin((bounds.width() - logoSize.width()) / 2.0, bounds.height() * 0.40 - logoSize.height() / 2.0);
	painter.drawPixmap(logoOrigin, this->logo_);

	QFont subtitleFont = painter.font();
	subtitleFont.setPixelSize(12);
	subtitleFont.setWeight(QFont::Medium);
	subtitleFont.setLetterSpacing(QFont::AbsoluteSpacing, 3.0);
	painter.setFont(subtitleFont);
	painter.setPen(QColor(0x8B, 0x8F, 0x96));
	painter.drawText(QRectF(0, logoOrigin.y() + logoSize.height() + SPACE_4, bounds.width(), 18), Qt::AlignHCenter | Qt::AlignVCenter, SUBTITLE);

	QFont statusFont = painter.font();
	statusFont.setPixelSize(12);
	statusFont.setWeight(QFont::Normal);
	statusFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.0);
	painter.setFont(statusFont);
	painter.setPen(QColor(0xB8, 0xBC, 0xC4));
	painter.drawText(QRect(TEXT_MARGIN, bounds.bottom() - 40, bounds.width() - 2 * TEXT_MARGIN, 24), Qt::AlignLeft | Qt::AlignVCenter, this->status_);

	const QRect track(0, bounds.bottom() - PROGRESS_HEIGHT + 1, bounds.width(), PROGRESS_HEIGHT);
	painter.fillRect(track, QColor(255, 255, 255, 30));
	painter.fillRect(QRect(track.left(), track.top(), static_cast<int>(track.width() * this->progress_), track.height()), QColor(ThemeSupport::ACCENT));

	painter.setPen(QColor(0x3A, 0x3D, 0x44));
	painter.drawRect(bounds.adjusted(0, 0, -1, -1));
}

ui::SplashWindow::SplashWindow(const QPixmap& logo) : QWidget(nullptr, Qt::SplashScreen | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus), logo_(logo) {
	this->setAttribute(Qt::WA_ShowWithoutActivating, true);
	this->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	this->setFixedSize(WINDOW_SIZE);

	if (const QScreen* screen = QGuiApplication::primaryScreen()) {
		QRect frame = this->frameGeometry();
		frame.moveCenter(screen->availableGeometry().center());
		this->move(frame.topLeft());
	}
}

void ui::SplashWindow::setProgress(const QString& status, double progress) {
	this->status_ = status;
	this->progress_ = std::clamp(progress, 0.0, 1.0);
	this->repaint();
}
