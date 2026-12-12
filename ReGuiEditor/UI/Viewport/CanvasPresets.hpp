#pragma once
#include <QtCore/QString>

namespace ui {
	struct CanvasPreset {
		int width;
		int height;
	};

	// Sizes offered for the game GUI's canvas.
	constexpr CanvasPreset CANVAS_PRESETS[] = {
		{ 1280, 720 }, { 1366, 768 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3440, 1440 }, { 3840, 2160 }
	};

	[[nodiscard]] inline QString formatCanvasSize(int width, int height) {
		return QString("%1 x %2").arg(width).arg(height);
	}
}
