#pragma once
#include <string>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	class LanguageManager {
		static constexpr const char* LANGUAGES_PATH = "$GAME_DATA/Gui/Language/languages.json";
		static constexpr const char* LANGUAGE_ROOT = "$GAME_DATA/Gui/Language";

		struct LanguageEntry {
			std::string name;
			std::string folderName;
			std::vector<std::string> interfaceTagFiles;
		};

		platform::FileSystem& fileSystem_;

		std::string currentLanguage_;
		std::string currentFolder_;
		std::vector<LanguageEntry> availableLanguages_;
	public:
		explicit LanguageManager(platform::FileSystem& fileSystem) : fileSystem_(fileSystem) {}

		[[nodiscard]] bool initialize(const std::string& defaultLanguage = "english");

		[[nodiscard]] const std::string& getCurrentLanguage() const { return this->currentLanguage_; }
		[[nodiscard]] const std::string& getCurrentFolder() const { return this->currentFolder_; }
		void setCurrentLanguage(const std::string& language);
	};
}
