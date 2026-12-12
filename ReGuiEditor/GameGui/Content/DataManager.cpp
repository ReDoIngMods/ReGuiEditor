#include "DataManager.hpp"

#include "DataFileIndex.hpp"
#include "MemoryDataStream.hpp"

#include <Platform/FileSystem/FileSystem.hpp>

#include <MyGui/MyGUI_IDataStream.h>
#include <MyGui/MyGUI_Types.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

std::vector<gamegui::DataFileIndex::SearchFolder> gamegui::DataManager::resolveSearchFolders() const {
	std::vector<DataFileIndex::SearchFolder> folders;
	folders.reserve(this->searchDirectories_.size());

	for (const DataManager::SearchDirectory& searchDirectory : this->searchDirectories_) {
		DataFileIndex::SearchFolder folder;
		folder.configuredPath = searchDirectory.path;
		folder.recursive = searchDirectory.recursive;

		if (const auto resolved = this->fileSystem_.resolve(searchDirectory.path))
			folder.resolvedPath = resolved->string();

		folders.push_back(std::move(folder));
	}

	return folders;
}

bool gamegui::DataManager::executeLookup(bool forceRebuild, const std::string& pattern, std::string& path) const {
	this->dataFileIndex_.update(this->resolveSearchFolders(), forceRebuild);
	return this->dataFileIndex_.findFirst(pattern, path);
}

MyGUI::IDataStream* gamegui::DataManager::getData(const std::string& name) const {
	const std::string& path = this->getDataPath(name);
	if (path.empty())
		return nullptr;

	std::vector<uint8_t> content;
	if (!this->fileSystem_.readFile(path, content))
		return nullptr;

	return new MemoryDataStream(std::move(content));
}

bool gamegui::DataManager::isDataExist(const std::string& name) const {
	return !this->getDataPath(name).empty();
}

const MyGUI::VectorString& gamegui::DataManager::getDataListNames(const std::string& pattern) const {
	this->lastNames_.clear();

	this->dataFileIndex_.update(this->resolveSearchFolders(), false);
	this->dataFileIndex_.collectNames(pattern == "*.*" ? "" : pattern, this->lastNames_);
	return this->lastNames_;
}

const std::string& gamegui::DataManager::getDataPath(const std::string& name) const {
	this->lastPath_.clear();

	if (name.starts_with("$")) {
		this->lastPath_ = name;
		return this->lastPath_;
	}

	const std::string pattern = (name == "*.*") ? std::string() : name;
	if (!this->executeLookup(false, pattern, this->lastPath_) && !this->executeLookup(true, pattern, this->lastPath_))
		this->lastPath_.clear();

	return this->lastPath_;
}

void gamegui::DataManager::addSearchDirectory(const std::string& path, bool recursive) {
	this->searchDirectories_.push_back({ path, recursive });
}

void gamegui::DataManager::removeSearchDirectory(const std::string& path) {
	std::erase_if(this->searchDirectories_, [&path](const SearchDirectory& directory) -> bool {
		return directory.path == path;
	});
}
