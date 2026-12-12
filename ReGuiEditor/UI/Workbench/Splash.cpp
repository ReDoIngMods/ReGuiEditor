#include "Splash.hpp"

#include "SplashWindow.hpp"

#include <Platform/FileSystem/FileSystem.hpp>
#include <Platform/Imaging/SvgRasterizer.hpp>

#include <QtCore/QString>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtGui/QPixmap>
#include <QtGui/QScreen>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>

#include <algorithm>
#include <cstdint>
#include <vector>

ui::Splash::Splash(platform::FileSystem& fileSystem, int stepCount) : stepCount_(std::max(1, stepCount)) {
	const qreal ratio = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;

	QPixmap logo;
	std::vector<uint8_t> svg;
	if (fileSystem.readFile(LOGO_PATH, svg)) {
		uint32_t width = static_cast<uint32_t>(LOGO_WIDTH * ratio + 0.5);
		uint32_t height = platform::SVG_KEEP_SIZE;

		std::vector<uint8_t> pixels;
		if (platform::SvgRasterizer::renderSVG(svg, width, height, 0xFFFFFFFF, pixels)) {
			logo = QPixmap::fromImage(QImage(pixels.data(), static_cast<int>(width), static_cast<int>(height), static_cast<qsizetype>(width) * 4, QImage::Format_ARGB32).copy());
			logo.setDevicePixelRatio(ratio);
		}
	}

	this->window_ = std::make_unique<SplashWindow>(logo);
	this->window_->show();
	QApplication::processEvents();
}

ui::Splash::~Splash() = default;

void ui::Splash::beginStep(std::string_view text) {
	++this->completedSteps_;
	this->setStatus(text);
}

void ui::Splash::setStatus(std::string_view text) {
	this->window_->setProgress(QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size())), static_cast<double>(this->completedSteps_) / this->stepCount_);
	QApplication::processEvents();
}

void ui::Splash::finish(QWidget* window) {
	this->window_->close();
	window->raise();
	window->activateWindow();
}
