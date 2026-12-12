#include "ContentBrowser.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Text/FuzzySearch.hpp>

#include <Platform/FileSystem/FileSystem.hpp>
#include <Platform/Steam/UgcCatalog.hpp>
#include <Platform/Steam/UgcMod.hpp>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

uint64_t editor::ContentBrowser::getModsRevision() const {
	return this->ugcCatalog_.getRevision();
}

void editor::ContentBrowser::resetSelection() {
	if (!this->isSaving_)
		this->selectedFile_.clear();
	this->highlightedFile_.clear();
}

void editor::ContentBrowser::refreshListing() {
	this->resetSelection();
	this->entries_.clear();
	this->isListingValid_ = false;

	if (this->selectedContentPath_.empty())
		return;

	const std::string directory = (this->selectedContentPath_ / this->currentPath_).string();
	this->isListingValid_ = this->fileSystem_.listDirectory(directory, this->entries_);
}

void editor::ContentBrowser::reset(const std::filesystem::path& contentPath, const std::filesystem::path& path, bool allowDirectorySelection, bool isSaving) {
	this->allowDirectorySelection_ = allowDirectorySelection;
	this->isSaving_ = isSaving;
	this->selectedFile_.clear();
	this->pathMessage_.clear();

	this->selectedContentPath_ = contentPath;
	this->currentPath_ = path;
	this->refreshListing();
}

editor::FilePickerResult editor::ContentBrowser::getResult() const {
	FilePickerResult result;
	result.contentPath = this->selectedContentPath_;
	result.selectedPath = this->currentPath_ / this->selectedFile_;
	return result;
}

void editor::ContentBrowser::selectContent(const std::filesystem::path& contentPath) {
	this->selectedContentPath_ = contentPath;

	this->currentPath_.clear();
	this->pathMessage_.clear();

	this->refreshListing();
}

void editor::ContentBrowser::navigateUp() {
	if (this->currentPath_.empty())
		return;

	this->currentPath_ = this->currentPath_.parent_path();
	this->refreshListing();
}

void editor::ContentBrowser::enterDirectory(const std::string& name) {
	this->currentPath_ /= name;
	this->refreshListing();
}

void editor::ContentBrowser::submitPath(const std::string& enteredPath) {
	this->pathMessage_.clear();

	const size_t separator = enteredPath.find_first_of("/\\");
	const std::string root = enteredPath.substr(0, separator);
	if (!root.starts_with('$')) {
		this->pathMessage_ = "Path must start with $CONTENT_<modId> or a game directory such as $GAME_DATA.";
		return;
	}

	const std::filesystem::path relative(separator == std::string::npos ? "" : enteredPath.substr(separator + 1));
	const bool escapesRoot = relative.is_absolute() || std::any_of(relative.begin(), relative.end(), [](const std::filesystem::path& part) -> bool {
		return part == "..";
	});

	if (escapesRoot) {
		this->pathMessage_ = "Path must stay inside the selected root.";
		return;
	}

	std::vector<platform::DirectoryEntry> probe;
	if (!this->fileSystem_.listDirectory((std::filesystem::path(root) / relative).string(), probe)) {
		this->pathMessage_ = "Folder does not exist or cannot be accessed.";
		return;
	}

	this->selectedContentPath_ = root;
	this->currentPath_ = relative;

	this->refreshListing();
}

void editor::ContentBrowser::selectFile(const std::string& name, bool isDirectory) {
	this->highlightedFile_ = name;
	if (!isDirectory || this->allowDirectorySelection_)
		this->selectedFile_ = name;
	else if (!this->isSaving_)
		this->selectedFile_.clear();
}

void editor::ContentBrowser::setFileName(const std::string& name) {
	this->selectedFile_ = name;
	this->highlightedFile_ = name;
}

std::filesystem::path editor::ContentBrowser::getDisplayedPath() const {
	std::filesystem::path displayed = this->selectedContentPath_;
	if (!this->currentPath_.empty())
		displayed /= this->currentPath_;

	return displayed;
}

std::vector<size_t> editor::ContentBrowser::getVisibleEntryOrder(std::string_view query) const {
	std::vector<std::pair<size_t, int>> ranked;
	for (size_t index = 0; index < this->entries_.size(); ++index) {
		const auto score = base::fuzzyCalculateScore(query, this->entries_[index].name);
		if (score)
			ranked.emplace_back(index, *score);
	}

	if (!query.empty()) {
		std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) -> bool {
			return a.second > b.second;
		});
	}

	std::vector<size_t> order;
	order.reserve(ranked.size());
	for (const auto& [index, score] : ranked)
		order.push_back(index);

	return order;
}

std::vector<std::shared_ptr<platform::UgcMod>> editor::ContentBrowser::getVisibleMods(bool local, std::string_view query) const {
	using ScoredEntry = std::pair<std::shared_ptr<platform::UgcMod>, int>;

	std::vector<ScoredEntry> scored;
	for (const std::shared_ptr<platform::UgcMod>& mod : this->ugcCatalog_.getMods()) {
		if (mod->isLocal() != local)
			continue;

		if (mod->getType() != platform::UgcModType::BlocksAndParts && mod->getType() != platform::UgcModType::CustomGame)
			continue;

		const auto score = base::fuzzyCalculateScore(query, mod->getName());
		if (score)
			scored.emplace_back(mod, *score);
	}

	std::stable_sort(scored.begin(), scored.end(), [](const ScoredEntry& a, const ScoredEntry& b) -> bool {
		if (a.second != b.second)
			return a.second > b.second;

		const int comparison = std::strcmp(a.first->getName().c_str(), b.first->getName().c_str());
		if (comparison != 0)
			return comparison < 0;

		return a.first->getName() < b.first->getName();
	});

	std::vector<std::shared_ptr<platform::UgcMod>> mods;
	mods.reserve(scored.size());
	for (auto& [mod, score] : scored)
		mods.push_back(std::move(mod));

	return mods;
}

std::vector<const editor::GameDirectory*> editor::ContentBrowser::getVisibleGameDirectories(std::string_view query) const {
	std::vector<const GameDirectory*> visible;
	for (const editor::GameDirectory& directory : GAME_DIRECTORIES) {
		if (base::fuzzyCalculateScore(query, directory.name))
			visible.push_back(&directory);
	}

	return visible;
}
