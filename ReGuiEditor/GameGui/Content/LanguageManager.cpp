#include "LanguageManager.hpp"

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONObject.hpp>
#include <Base/Json/JSONValue.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <MyGui/MyGUI_LanguageManager.h>

#include <format>
#include <string>
#include <utility>
#include <vector>

bool gamegui::LanguageManager::initialize(const std::string& defaultLanguage) {
	base::JSONValue root;
	if (!this->fileSystem_.readJsonFile(LANGUAGES_PATH, root))
		return false;

	if (!root.isType(base::JSONType::Object)) {
		LOG_ERROR(CATEGORY_GUI, "Invalid format in languages.json: root is not an object.");
		return false;
	}

	for (const auto& [name, value] : root.as<base::JSONObject>()) {
		const std::string* folder = value.get<std::string>();
		if (!folder) {
			LOG_WARNING(CATEGORY_GUI, "Skipping language '{}': the value is not a string.", name);
			continue;
		}

		const std::string languageFolder = std::format("{}/{}", LANGUAGE_ROOT, *folder);

		std::vector<platform::DirectoryEntry> files;
		if (!this->fileSystem_.listDirectory(languageFolder, files, true, false)) {
			LOG_WARNING(CATEGORY_GUI, "Failed to list the directory of language '{}': {}", name, languageFolder);
			continue;
		}

		LanguageManager::LanguageEntry entry;
		entry.name = name;
		entry.folderName = *folder;
		for (const platform::DirectoryEntry& file : files) {
			if (file.name.find("InterfaceTags") != std::string::npos && file.name.ends_with(".txt"))
				entry.interfaceTagFiles.push_back(std::format("{}/{}", languageFolder, file.name));
		}

		this->availableLanguages_.push_back(std::move(entry));
	}

	this->setCurrentLanguage(defaultLanguage);
	return !this->currentLanguage_.empty();
}

void gamegui::LanguageManager::setCurrentLanguage(const std::string& language) {
	const LanguageManager::LanguageEntry* selected = nullptr;
	for (const LanguageManager::LanguageEntry& entry : this->availableLanguages_) {
		if (entry.name == language || entry.folderName == language) {
			selected = &entry;
			break;
		}
	}

	if (!selected) {
		LOG_ERROR(CATEGORY_GUI, "Language '{}' is not available.", language);
		return;
	}

	this->currentLanguage_ = selected->name;
	this->currentFolder_ = selected->folderName;

	MyGUI::LanguageManager& languageManager = MyGUI::LanguageManager::getInstance();
	languageManager.clearUserTags();

	for (const std::string& tagFile : selected->interfaceTagFiles) {
		if (!languageManager.loadUserTags(tagFile))
			LOG_WARNING(CATEGORY_GUI, "Failed to load user tags from file: {}", tagFile);
	}
}
