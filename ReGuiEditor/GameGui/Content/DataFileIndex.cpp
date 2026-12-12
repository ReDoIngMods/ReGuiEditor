#include "DataFileIndex.hpp"

#include "PatternMatcher.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

template<typename Iterator>
void gamegui::DataFileIndex::forEachFile(const std::filesystem::path& basePath, Directory& directory) {
	std::error_code errorCode;
	Iterator iterator(basePath, std::filesystem::directory_options::skip_permission_denied, errorCode);

	const Iterator end{};
	while (!errorCode && iterator != end) {
		const std::filesystem::directory_entry& entry = *iterator;

		std::error_code entryError;
		if (!entry.is_directory(entryError) && !entryError) {
			Entry file;
			file.name = entry.path().filename().string();
			file.relativePath = entry.path().lexically_relative(basePath).generic_string();

			directory.files.push_back(std::move(file));
		}

		iterator.increment(errorCode);
	}
}

void gamegui::DataFileIndex::update(const std::vector<DataFileIndex::SearchFolder>& folders, bool forceRebuild) {
	bool matchesCurrent = !forceRebuild && (this->directories_.size() == folders.size());
	if (matchesCurrent) {
		for (size_t index = 0; index < folders.size(); ++index) {
			if (this->directories_[index].configuredPath == folders[index].configuredPath)
				continue;

			matchesCurrent = false;
			break;
		}
	}

	if (this->initialized_ && matchesCurrent)
		return;

	this->directories_.clear();
	this->directories_.resize(folders.size());

	for (size_t index = 0; index < folders.size(); ++index) {
		const DataFileIndex::SearchFolder& folder = folders[index];

		DataFileIndex::Directory& directory = this->directories_[index];
		directory.configuredPath = folder.configuredPath;

		if (folder.resolvedPath.empty())
			continue;

		const std::filesystem::path basePath(folder.resolvedPath);

		if (folder.recursive)
			forEachFile<std::filesystem::recursive_directory_iterator>(basePath, directory);
		else
			forEachFile<std::filesystem::directory_iterator>(basePath, directory);
	}

	this->initialized_ = true;
}

bool gamegui::DataFileIndex::findFirst(const std::string& pattern, std::string& path) const {
	const PatternMatcher matcher(pattern);

	for (const DataFileIndex::Directory& directory : this->directories_) {
		for (const DataFileIndex::Entry& entry : directory.files) {
			if (!matcher.matches(entry.name, entry.relativePath))
				continue;

			path = (std::filesystem::path(directory.configuredPath) / entry.relativePath).string();
			return true;
		}
	}

	return false;
}

void gamegui::DataFileIndex::collectNames(const std::string& pattern, std::vector<std::string>& names) const {
	const PatternMatcher matcher(pattern);

	for (const DataFileIndex::Directory& directory : this->directories_) {
		for (const DataFileIndex::Entry& entry : directory.files) {
			if (matcher.matches(entry.name, entry.relativePath))
				names.push_back(entry.name);
		}
	}
}
