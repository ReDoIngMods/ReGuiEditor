#include "ThumbnailLoader.hpp"

#include <UI/Widgets/ThumbnailDecodeTask.hpp>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>


#include <cstdint>
#include <system_error>
#include <vector>

ui::ThumbnailLoader::ThumbnailLoader(platform::FileSystem& fileSystem, base::HotReloadManager& hotReload, QObject* parent) : QObject(parent), base::HotReloadable(hotReload), fileSystem_(fileSystem) {
	this->pool_.setMaxThreadCount(2);

	std::vector<uint8_t> bytes;
	if (fileSystem.readFile(PLACEHOLDER_PATH, bytes))
		this->placeholder_.loadFromData(bytes.data(), static_cast<uint>(bytes.size()));

	if (this->placeholder_.isNull())
		LOG_WARNING(CATEGORY_UI, "Failed to load the missing thumbnail placeholder.");
}

ui::ThumbnailLoader::~ThumbnailLoader() {
	this->unregister();
	this->pool_.clear();
	this->pool_.waitForDone();
}

void ui::ThumbnailLoader::request(const QString& path) {
	if (this->cache_.contains(path) || this->pending_.contains(path))
		return;

	// Paths come as virtual ones ($CONTENT_..., $RGE_DATA/...); the image reader needs a real file.
	const auto resolved = this->fileSystem_.resolve(path.toStdString());
	if (!resolved) {
		this->deliver(path, QImage());
		return;
	}

	// Remember the file as it is now; a later write means the preview changed.
	{
		std::error_code error;
		const std::filesystem::file_time_type writeTime = std::filesystem::last_write_time(*resolved, error);

		const std::scoped_lock lock(this->watchMutex_);
		this->watched_[path] = WatchedImage{ *resolved, error ? std::filesystem::file_time_type{} : writeTime };
	}

	this->pending_.insert(path);
	this->pool_.start(new ThumbnailDecodeTask(this, path, QString::fromStdWString(resolved->wstring())));
}

void ui::ThumbnailLoader::deliver(const QString& path, const QImage& image) {
	this->pending_.remove(path);

	const QImage& result = image.isNull() ? this->placeholder_ : image;
	this->cache_.insert(path, result);
	Q_EMIT this->onThumbnailReady(path, result);
}

bool ui::ThumbnailLoader::hasSourceChanged() const {
	const std::scoped_lock lock(this->watchMutex_);

	for (const auto& [path, watched] : this->watched_) {
		std::error_code error;
		const std::filesystem::file_time_type writeTime = std::filesystem::last_write_time(watched.file, error);
		if (!error && writeTime != watched.writeTime)
			return true;
	}

	return false;
}

void ui::ThumbnailLoader::reload() {
	std::vector<QString> changed;
	{
		const std::scoped_lock lock(this->watchMutex_);
		for (const auto& [path, watched] : this->watched_) {
			std::error_code error;
			const std::filesystem::file_time_type writeTime = std::filesystem::last_write_time(watched.file, error);
			if (!error && writeTime != watched.writeTime)
				changed.push_back(path);
		}
	}

	// Decoding again delivers onThumbnailReady, which updates whatever shows the image.
	for (const QString& path : changed) {
		this->cache_.remove(path);
		this->request(path);
	}
}
