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

	if (this->isComputerMode()) {
		// No folder is the list of drives.
		this->isListingValid_ = this->currentPath_.empty() ? platform::FileSystem::listDrives(this->entries_) : this->fileSystem_.listDirectory(this->currentPath_, this->entries_);
		return;
	}

	const std::string directory = (this->selectedContentPath_ / this->currentPath_).string();
	this->isListingValid_ = this->fileSystem_.listDirectory(directory, this->entries_);
}

void editor::ContentBrowser::setComputerMode(bool enabled, const std::filesystem::path& computerFolder) {
	if (enabled == this->isComputerMode() || (enabled && !this->allowComputer_))
		return;

	this->pathMessage_.clear();
	if (enabled) {
		this->savedContentPath_ = this->selectedContentPath_;
		this->savedContentFolder_ = this->currentPath_;
		this->selectedContentPath_ = COMPUTER_ROOT;
		this->currentPath_ = this->savedComputerFolder_.empty() ? computerFolder : this->savedComputerFolder_;
	} else {
		this->savedComputerFolder_ = this->currentPath_;
		this->selectedContentPath_ = this->savedContentPath_;
		this->currentPath_ = this->savedContentFolder_;
	}

	this->selectedFile_.clear();
	this->refreshListing();
}

std::filesystem::path editor::ContentBrowser::getOpenFolder() const {
	return this->isComputerMode() ? this->currentPath_ : this->selectedContentPath_ / this->currentPath_;
}

bool editor::ContentBrowser::canModify() const {
	if (this->selectedContentPath_.empty())
		return false;

	if (this->isComputerMode())
		return !this->currentPath_.empty();

	if (platform::FileSystem::isGameDirectory(this->selectedContentPath_))
		return false;

	for (const std::shared_ptr<platform::UgcMod>& mod : this->ugcCatalog_.getMods()) {
		if (mod->getContentPath() == this->selectedContentPath_)
			return mod->isLocal();
	}

	return true;
}

// A name that Windows allows for a file or folder.
static bool isValidEntryName(const std::string& name) {
	if (name.empty() || name == "." || name == ".." || name.back() == ' ' || name.back() == '.')
		return false;

	return name.find_first_of("<>:\"/\\|?*") == std::string::npos;
}

bool editor::ContentBrowser::createFolder(std::string& error) {
	if (!this->canModify()) {
		error = "Folders cannot be made here.";
		return false;
	}

	const std::filesystem::path folder = this->getOpenFolder();
	std::vector<platform::DirectoryEntry> taken;
	if (!this->fileSystem_.listDirectory(folder, taken)) {
		error = "The folder cannot be read.";
		return false;
	}

	std::string name = "New folder";
	for (int number = 2; std::any_of(taken.begin(), taken.end(), [&name](const platform::DirectoryEntry& entry) -> bool { return _stricmp(entry.name.c_str(), name.c_str()) == 0; }); ++number)
		name = "New folder (" + std::to_string(number) + ")";

	if (!this->fileSystem_.createDirectory(folder / name)) {
		error = "The folder could not be made.";
		return false;
	}

	this->refreshListing();
	this->highlightedFile_ = name;
	if (this->allowDirectorySelection_)
		this->selectedFile_ = name;

	return true;
}

bool editor::ContentBrowser::renameEntry(const std::string& from, const std::string& to, std::string& error) {
	if (!this->canModify()) {
		error = "Files cannot be renamed here.";
		return false;
	}

	if (from == to)
		return true;

	if (!isValidEntryName(to)) {
		error = "A name cannot be empty, end with a space or dot, or contain any of  < > : \" / \\ | ? *";
		return false;
	}

	const std::filesystem::path folder = this->getOpenFolder();
	if (!this->fileSystem_.renamePath(folder / from, folder / to)) {
		error = "'" + to + "' exists already, or the file is in use.";
		return false;
	}

	this->refreshListing();
	this->highlightedFile_ = to;
	if (this->selectedFile_ == from || this->allowDirectorySelection_)
		this->selectedFile_ = to;

	return true;
}

bool editor::ContentBrowser::deleteEntry(const std::string& name, std::string& error) {
	if (!this->canModify() || name.empty()) {
		error = "Nothing can be deleted here.";
		return false;
	}

	if (!this->fileSystem_.moveToRecycleBin(this->getOpenFolder() / name)) {
		error = "'" + name + "' could not be deleted. It may be in use.";
		return false;
	}

	this->selectedFile_.clear();
	this->refreshListing();
	return true;
}

void editor::ContentBrowser::selectDiskFolder(const std::filesystem::path& folder) {
	this->selectedContentPath_ = COMPUTER_ROOT;
	this->currentPath_ = folder;
	this->pathMessage_.clear();
	this->refreshListing();
}

void editor::ContentBrowser::reset(const std::filesystem::path& contentPath, const std::filesystem::path& path, bool allowDirectorySelection, bool isSaving, bool allowComputer) {
	this->allowDirectorySelection_ = allowDirectorySelection;
	this->isSaving_ = isSaving;
	this->allowComputer_ = allowComputer;
	this->savedContentPath_.clear();
	this->savedContentFolder_.clear();
	this->savedComputerFolder_.clear();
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

	const std::filesystem::path parent = this->currentPath_.parent_path();
	// The parent of a drive is the list of drives.
	this->currentPath_ = parent == this->currentPath_ ? std::filesystem::path() : parent;
	this->refreshListing();
}

void editor::ContentBrowser::enterDirectory(const std::string& name) {
	this->currentPath_ /= name;
	this->refreshListing();
}

void editor::ContentBrowser::submitPath(const std::string& enteredPath) {
	this->pathMessage_.clear();

	if (this->allowComputer_ && std::filesystem::path(enteredPath).is_absolute()) {
		std::vector<platform::DirectoryEntry> probe;
		const std::filesystem::path folder = std::filesystem::path(enteredPath).lexically_normal();
		if (!this->fileSystem_.listDirectory(folder, probe)) {
			this->pathMessage_ = "Folder does not exist or cannot be accessed.";
			return;
		}

		this->selectDiskFolder(folder);
		return;
	}

	if (this->isComputerMode()) {
		this->pathMessage_ = "Path must start with a drive, like C:/Videos.";
		return;
	}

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
	if (this->isComputerMode())
		return this->currentPath_;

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
