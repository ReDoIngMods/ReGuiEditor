#pragma once
#include <Base/HotReload/HotReloadable.hpp>

#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QThreadPool>
#include <QtGui/QImage>

#include <filesystem>
#include <mutex>
#include <string>
#include <unordered_map>

namespace base {
	class HotReloadManager;
}

namespace platform {
	class FileSystem;
}

namespace ui {
	// Decodes preview images off the UI thread. All members are used from the UI thread only.
	class ThumbnailLoader : public QObject, public base::HotReloadable {
		Q_OBJECT

		static constexpr const char* PLACEHOLDER_PATH = "$RGE_DATA/Images/thumbnail_missing.jpg";

		// The image files that were decoded and when they were written, so a changed preview is decoded again. The hot reload
		// manager reads this from another thread.
		struct WatchedImage {
			std::filesystem::path file;
			std::filesystem::file_time_type writeTime;
		};

		QThreadPool pool_;
		QImage placeholder_;
		QHash<QString, QImage> cache_;
		QSet<QString> pending_;

		platform::FileSystem& fileSystem_;

		mutable std::mutex watchMutex_;
		std::unordered_map<QString, WatchedImage> watched_;
	public:
		ThumbnailLoader(platform::FileSystem& fileSystem, base::HotReloadManager& hotReload, QObject* parent);
		~ThumbnailLoader() override;

		[[nodiscard]] bool hasSourceChanged() const override;
		void reload() override;
		[[nodiscard]] std::string getName() const override { return "Mod previews"; }

		// Shown until (or instead of) the real image.
		[[nodiscard]] const QImage& placeholder() const { return this->placeholder_; }

		// The decoded image if it is already loaded, otherwise a null image.
		[[nodiscard]] QImage cached(const QString& path) const { return this->cache_.value(path); }

		// Starts decoding unless the image is loaded or on its way; `onThumbnailReady` follows.
		void request(const QString& path);

		// Called on the UI thread by finished decode tasks.
		void deliver(const QString& path, const QImage& image);

	Q_SIGNALS:
		// A failed decode delivers the placeholder.
		void onThumbnailReady(const QString& path, const QImage& image);
	};
}
