#pragma once
#include <QtCore/QString>

#include <functional>

class QWidget;

namespace ui {
	// Called from the worker thread to show a line of progress under the message.
	using BusyReporter = std::function<void(const QString&)>;

	// Runs `work` on a worker thread so the window keeps responding. If it takes longer than a moment, a modal "busy" dialog
	// dims `window`. `onFinished` runs on the calling thread with the result of `work`. The caller must keep everything else
	// away from whatever `work` uses until then.
	void runBusy(QWidget* window, const QString& message, std::function<bool(const BusyReporter&)> work, std::function<void(bool)> onFinished);
}
