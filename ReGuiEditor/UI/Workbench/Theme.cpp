#include "Theme.hpp"

#include <UI/Widgets/Scale.hpp>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QFontDatabase>
#include <QtGui/QPalette>
#include <QtWidgets/QApplication>

#include <algorithm>
#include <cstdint>
#include <vector>

void ui::ThemeSupport::applyPalette(QApplication& application) {
	const QColor window(0x25, 0x27, 0x2B);
	const QColor base(0x2B, 0x2D, 0x31);
	const QColor text(0xE3, 0xE5, 0xE8);
	const QColor disabledText(0x8B, 0x8F, 0x96);
	const QColor accent(ThemeSupport::ACCENT_FILL);

	QPalette palette;
	palette.setColor(QPalette::Window, window);
	palette.setColor(QPalette::WindowText, text);
	palette.setColor(QPalette::Base, base);
	palette.setColor(QPalette::AlternateBase, QColor(0x28, 0x2A, 0x2E));
	palette.setColor(QPalette::ToolTipBase, QColor(0x1B, 0x1C, 0x1F));
	palette.setColor(QPalette::ToolTipText, text);
	palette.setColor(QPalette::PlaceholderText, QColor(0x6E, 0x73, 0x7B));
	palette.setColor(QPalette::Text, text);
	palette.setColor(QPalette::Button, QColor(0x34, 0x37, 0x3D));
	palette.setColor(QPalette::ButtonText, text);
	palette.setColor(QPalette::BrightText, Qt::white);
	palette.setColor(QPalette::Highlight, accent);
	palette.setColor(QPalette::HighlightedText, Qt::white);
	palette.setColor(QPalette::Link, QColor(ThemeSupport::ACCENT_TEXT));
	palette.setColor(QPalette::LinkVisited, QColor(ThemeSupport::ACCENT_TEXT));

	palette.setColor(QPalette::Light, QColor(0x55, 0x59, 0x62));
	palette.setColor(QPalette::Midlight, QColor(0x3E, 0x41, 0x48));
	palette.setColor(QPalette::Mid, QColor(0x34, 0x37, 0x3D));
	palette.setColor(QPalette::Dark, QColor(0x1B, 0x1C, 0x1F));
	palette.setColor(QPalette::Shadow, QColor(0x10, 0x11, 0x13));

	for (const QPalette::ColorRole role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
		palette.setColor(QPalette::Disabled, role, disabledText);

	application.setPalette(palette);
}

void ui::setBodyFontSize(QApplication& application, int pixelSize) {
	const int size = std::clamp(pixelSize, ThemeSupport::MIN_BODY_FONT_SIZE, ThemeSupport::MAX_BODY_FONT_SIZE);
	setScale(static_cast<double>(size) / BASE_FONT_SIZE);

	QFont font = application.font();
	font.setPixelSize(size);
	application.setFont(font);
}

bool ui::applyTheme(QApplication& application, platform::FileSystem& fileSystem) {
	application.setStyle("Fusion");
	ThemeSupport::applyPalette(application);

	for (const char* path : ThemeSupport::FONT_PATHS) {
		std::vector<uint8_t> data;
		if (!fileSystem.readFile(path, data)) {
			LOG_ERROR(CATEGORY_UI, "Failed to read the font '{}'.", path);
			return false;
		}

		if (QFontDatabase::addApplicationFontFromData(QByteArray(reinterpret_cast<const char*>(data.data()), static_cast<qsizetype>(data.size()))) < 0) {
			LOG_ERROR(CATEGORY_UI, "Failed to load the font '{}'.", path);
			return false;
		}
	}

	QFont font(ThemeSupport::BODY_FONT_FAMILY);
	font.setPixelSize(BASE_FONT_SIZE);
	application.setFont(font);
	return true;
}
