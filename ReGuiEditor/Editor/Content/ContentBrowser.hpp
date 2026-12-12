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
	struct FilePickerResult {
		std::filesystem::path contentPath;
		std::filesystem::path selectedPath;

		[[nodiscard]] bool isValid() const {
			return !this->contentPath.empty() && !this->selectedPath.empty();
		}

		[[nodiscard]] std::string getFullPath() const {
			if (!this->isValid())
				return {};

			return (this->contentPath / this->selectedPath).generic_string();
		}
	};

	struct FilePickerRequest {
		std::string title;

		std::filesystem::path defaultContentPath;
		std::filesystem::path defaultPath;

		bool allowDirectorySelection = false;

		// A file that does not exist yet may be chosen, and the file name stays when the user browses on.
		bool isSaving = false;

		// Text of the button that confirms; "Open" when empty.
		std::string confirmText;

		// What the file name field starts with, and the ending added to a name typed without one (e.g. ".relayout").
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

		std::filesystem::path selectedContentPath_;
		std::filesystem::path currentPath_;

		std::vector<platform::DirectoryEntry> entries_;
		bool isListingValid_ = false;
		std::string pathMessage_;

		std::string selectedFile_;
		std::string highlightedFile_;

		void resetSelection();
		void refreshListing();
	public:
		ContentBrowser(platform::FileSystem& fileSystem, platform::UgcCatalog& ugcCatalog) : fileSystem_(fileSystem), ugcCatalog_(ugcCatalog) {}

		// Changes when the mods are loaded again.
		[[nodiscard]] uint64_t getModsRevision() const;

		void reset(const std::filesystem::path& contentPath, const std::filesystem::path& path, bool allowDirectorySelection = false, bool isSaving = false);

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
