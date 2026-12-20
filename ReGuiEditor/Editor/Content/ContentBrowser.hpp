#pragma once
#include <Platform/FileSystem/FileSystem.hpp>
#include <Platform/Steam/UgcMod.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace platform {
	class UgcCatalog;
}

namespace editor {
	// The root of the "Computer" mode of the file picker: the disk, folder by folder.
	inline constexpr const char* COMPUTER_ROOT = "$COMPUTER";

	struct FilePickerResult {
		std::filesystem::path contentPath;
		std::filesystem::path selectedPath;

		// A file of the computer's own disk, not of a mod or game directory: selectedPath is the whole path.
		[[nodiscard]] bool isComputer() const {
			return this->contentPath == COMPUTER_ROOT;
		}

		[[nodiscard]] bool isValid() const {
			return !this->contentPath.empty() && !this->selectedPath.empty();
		}

		[[nodiscard]] std::string getFullPath() const {
			if (!this->isValid())
				return {};

			if (this->isComputer())
				return this->selectedPath.generic_string();

			return (this->contentPath / this->selectedPath).generic_string();
		}
	};

	struct FilePickerRequest {
		std::string title;

		std::filesystem::path defaultContentPath;
		std::filesystem::path defaultPath;

		bool allowDirectorySelection = false;

		// The picker has a second mode, "Computer", that browses the whole disk like a file explorer. It starts there when defaultContentPath is COMPUTER_ROOT.
		bool allowComputer = false;

		// A file that does not exist yet may be chosen, and the file name stays when the user browses on.
		bool isSaving = false;

		// Text of the button that confirms; "Open" when empty.
		std::string confirmText;

		// What the file name field starts with, and the ending added to a name typed without one (e.g. ".regui").
		std::string defaultFileName;
		std::string defaultExtension;

		// When not empty, only files ending in one of these (e.g. ".lua") are listed; folders always are.
		std::vector<std::string> extensions;
	};

	struct GameDirectory {
		const char* name;
		const char* contentPath;
	};

	class ContentBrowser final {
		static constexpr auto GAME_DIRECTORIES = std::to_array<GameDirectory>({
			{ "Game Data",      "$GAME_DATA"      },
			{ "Survival Data",  "$SURVIVAL_DATA"  },
			{ "Challenge Data", "$CHALLENGE_DATA" }
		});

		platform::FileSystem& fileSystem_;
		platform::UgcCatalog& ugcCatalog_;

		bool allowDirectorySelection_ = false;
		bool isSaving_ = false;
		bool allowComputer_ = false;

		// Where each mode was left when the other one was chosen.
		std::filesystem::path savedContentPath_;
		std::filesystem::path savedContentFolder_;
		std::filesystem::path savedComputerFolder_;

		std::filesystem::path selectedContentPath_;
		std::filesystem::path currentPath_;

		std::vector<platform::DirectoryEntry> entries_;
		bool isListingValid_ = false;
		std::string pathMessage_;

		std::string selectedFile_;
		std::string highlightedFile_;

		[[nodiscard]] std::filesystem::path getOpenFolder() const; // The open folder as a path the file system resolves
		void resetSelection();
		void refreshListing();
	public:
		ContentBrowser(platform::FileSystem& fileSystem, platform::UgcCatalog& ugcCatalog) : fileSystem_(fileSystem), ugcCatalog_(ugcCatalog) {}

		// Changes when the mods are loaded again.
		[[nodiscard]] uint64_t getModsRevision() const;

		void reset(const std::filesystem::path& contentPath, const std::filesystem::path& path, bool allowDirectorySelection = false, bool isSaving = false, bool allowComputer = false);

		[[nodiscard]] bool canUseComputer() const { return this->allowComputer_; }
		[[nodiscard]] bool isComputerMode() const { return this->selectedContentPath_ == COMPUTER_ROOT; }
		// Switches between the mods and game directories and the disk. The disk starts in `computerFolder` unless the picker was there before.
		void setComputerMode(bool enabled, const std::filesystem::path& computerFolder);
		void selectDiskFolder(const std::filesystem::path& folder);

		// Whether files can be made and deleted in the folder that is open: not in the game's own files, nor in Workshop mods, nor in the list of drives.
		[[nodiscard]] bool canModify() const;
		// Makes "New folder" (or the first free "New folder (2)") in the open folder and highlights it. `error` says why not.
		[[nodiscard]] bool createFolder(std::string& error);
		[[nodiscard]] bool renameEntry(const std::string& from, const std::string& to, std::string& error);
		// Moves the file or folder into the recycle bin.
		[[nodiscard]] bool deleteEntry(const std::string& name, std::string& error);

		void selectContent(const std::filesystem::path& contentPath);
		void navigateUp();
		void enterDirectory(const std::string& name);
		void refresh() { this->refreshListing(); }
		void submitPath(const std::string& enteredPath);
		void selectFile(const std::string& name, bool isDirectory);
		void setFileName(const std::string& name);

		[[nodiscard]] const std::filesystem::path& getSelectedContentPath() const { return this->selectedContentPath_; }
		[[nodiscard]] const std::filesystem::path& getCurrentPath() const { return this->currentPath_; }
		[[nodiscard]] std::filesystem::path getDisplayedPath() const;

		[[nodiscard]] const std::vector<platform::DirectoryEntry>& getEntries() const { return this->entries_; }
		[[nodiscard]] bool isListingValid() const { return this->isListingValid_; }
		[[nodiscard]] const std::string& getPathMessage() const { return this->pathMessage_; }

		[[nodiscard]] const std::string& getSelectedFile() const { return this->selectedFile_; }
		[[nodiscard]] const std::string& getHighlightedFile() const { return this->highlightedFile_; }
		[[nodiscard]] bool canConfirm() const { return !this->selectedFile_.empty() && !this->selectedContentPath_.empty(); }
		// The chosen file; only meaningful when canConfirm().
		[[nodiscard]] FilePickerResult getResult() const;

		[[nodiscard]] std::vector<size_t> getVisibleEntryOrder(std::string_view query) const;
		[[nodiscard]] std::vector<std::shared_ptr<platform::UgcMod>> getVisibleMods(bool local, std::string_view query) const;
		[[nodiscard]] std::vector<const GameDirectory*> getVisibleGameDirectories(std::string_view query) const;
	};
}
