#include "StyleSheets.hpp"

#include <UI/Workbench/Theme.hpp>
#include <UI/Widgets/Scale.hpp>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <QtCore/QRegularExpression>
#include <QtCore/QString>
#include <QtWidgets/QApplication>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

ui::StyleSheets::StyleSheets(QApplication& application, platform::FileSystem& fileSystem, base::HotReloadManager& hotReload) : base::HotReloadable(hotReload), application_(application), fileSystem_(fileSystem) {
	for (const char* file : STYLE_FILES)
		this->files_.emplace_back(file);

	this->writeTimes_.assign(this->files_.size(), 0);
}

bool ui::StyleSheets::load() {
	if (!this->apply())
		return false;

	this->rememberWriteTimes();
	return true;
}

bool ui::StyleSheets::hasSourceChanged() const {
	for (size_t index = 0; index < this->files_.size(); ++index) {
		int64_t writeTime = 0;
		if (this->fileSystem_.getWriteTime(this->files_[index], writeTime) && writeTime != this->writeTimes_[index])
			return true;
	}

	return false;
}

void ui::StyleSheets::reload() {
	// A file that fails to apply is retried only when it changes again.
	this->rememberWriteTimes();

	if (this->apply())
		LOG_INFO(CATEGORY_UI, "Reloaded the style sheets.");
}

void ui::StyleSheets::rememberWriteTimes() {
	for (size_t index = 0; index < this->files_.size(); ++index) {
		int64_t writeTime = 0;
		if (!this->fileSystem_.getWriteTime(this->files_[index], writeTime))
			writeTime = 0;

		this->writeTimes_[index] = writeTime;
	}
}

bool ui::StyleSheets::apply() {
	QString combined;

	for (const std::string& file : this->files_) {
		std::vector<uint8_t> data;
		if (!this->fileSystem_.readFile(file, data)) {
			LOG_ERROR(CATEGORY_UI, "Failed to read the style sheet '{}'.", file);
			return false;
		}

		combined += QString::fromUtf8(reinterpret_cast<const char*>(data.data()), static_cast<qsizetype>(data.size()));
		combined += QLatin1Char('\n');
	}

	// Lengths in the sheets are written for the 12 px font and scale with the interface font size.
	static const QRegularExpression lengths(QStringLiteral("(?<![\\w.])(\\d+)px\\b"));
	QString scaled;
	qsizetype last = 0;
	for (QRegularExpressionMatchIterator it = lengths.globalMatch(combined); it.hasNext();) {
		const QRegularExpressionMatch match = it.next();
		scaled += QStringView(combined).mid(last, match.capturedStart() - last);
		scaled += QString::number(px(match.captured(1).toInt())) + QStringLiteral("px");
		last = match.capturedEnd();
	}
	scaled += QStringView(combined).mid(last);
	combined = scaled;

	combined.replace(QStringLiteral("$ACCENT_FILL"), QString::fromLatin1(ThemeSupport::ACCENT_FILL));
	combined.replace(QStringLiteral("$ACCENT_TEXT"), QString::fromLatin1(ThemeSupport::ACCENT_TEXT));
	combined.replace(QStringLiteral("$ACCENT"), QString::fromLatin1(ThemeSupport::ACCENT));

	// url(...) needs a real path.
	const std::optional<std::filesystem::path> dataRoot = this->fileSystem_.resolve("$RGE_DATA");
	if (dataRoot)
		combined.replace(QStringLiteral("$RGE_DATA"), QString::fromStdString(std::filesystem::absolute(*dataRoot).generic_string()));

	this->application_.setStyleSheet(combined);
	return true;
}
