#include "BusyTask.hpp"

#include <UI/Widgets/BusyDialog.hpp>

#include <QtCore/QMetaObject>
#include <QtCore/QThread>
#include <QtCore/QTimer>

#include <memory>
#include <utility>

void ui::runBusy(QWidget* window, const QString& message, std::function<bool(const BusyReporter&)> work, std::function<void(bool)> onFinished) {
	BusyDialog* dialog = new BusyDialog(window, message);
	// It fades out when finished, so it goes away only after that.
	QObject::connect(dialog, &QDialog::finished, dialog, &QObject::deleteLater);

	const BusyReporter report = [dialog](const QString& text) -> void {
		QMetaObject::invokeMethod(dialog, [dialog, text]() -> void { dialog->setDetail(text); }, Qt::QueuedConnection);
	};

	// The result is written by the worker and read after it has finished.
	const std::shared_ptr<bool> result = std::make_shared<bool>(false);
	QThread* thread = QThread::create([work = std::move(work), report, result]() -> void {
		*result = work(report);
	});

	// Quick tasks finish before this fires, and then no dialog ever appears.
	QTimer::singleShot(BusyDialog::SHOW_DELAY_MILLISECONDS, dialog, [dialog]() -> void { dialog->open(); });

	QObject::connect(thread, &QThread::finished, window, [dialog, thread, result, onFinished = std::move(onFinished)]() -> void {
		dialog->finish();
		thread->deleteLater();

		onFinished(*result);
	});

	thread->start();
}
