#include "ThumbnailDecodeTask.hpp"

#include <UI/Widgets/ThumbnailLoader.hpp>

#include <QtCore/QMetaObject>
#include <QtCore/QSize>
#include <QtGui/QImageReader>

#include <utility>

QImage ui::ThumbnailDecodeTask::decode(const QString& path) {
	QImageReader reader(path);
	reader.setAutoTransform(true);

	const QSize size = reader.size();
	if (size.isValid() && (size.width() > MAX_WIDTH || size.height() > MAX_HEIGHT))
		reader.setScaledSize(size.scaled(MAX_WIDTH, MAX_HEIGHT, Qt::KeepAspectRatio));

	return reader.read();
}

void ui::ThumbnailDecodeTask::run() {
	QImage image = decode(this->filePath_);

	// The loader waits for its tasks in the destructor, so the pointer is valid here.
	QMetaObject::invokeMethod(this->loader_, [loader = this->loader_, path = this->path_, image = std::move(image)]() {
		loader->deliver(path, image);
	}, Qt::QueuedConnection);
}
