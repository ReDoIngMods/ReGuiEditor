#pragma once
#include <QtCore/QRunnable>
#include <QtCore/QString>
#include <QtGui/QImage>

namespace ui {
	class ThumbnailLoader;

	// Decodes one preview image on a pool thread and hands it to the loader on the UI thread.
	class ThumbnailDecodeTask final : public QRunnable {
		// Twice the 85 x 48 slot of the mod list, so high-DPI screens stay sharp.
		static constexpr int MAX_WIDTH = 192;
		static constexpr int MAX_HEIGHT = 108;

		ThumbnailLoader* loader_;
		QString path_;
		QString filePath_;

		[[nodiscard]] static QImage decode(const QString& path);
	public:
		ThumbnailDecodeTask(ThumbnailLoader* loader, QString path, QString filePath) : loader_(loader), path_(std::move(path)), filePath_(std::move(filePath)) {}

		void run() override;
	};
}
