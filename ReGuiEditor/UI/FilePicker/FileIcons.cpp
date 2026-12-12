#include "FileIcons.hpp"

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONValue.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <UI/Widgets/IconCache.hpp>

#include <QtGui/QPalette>
#include <QtWidgets/QApplication>

#include <algorithm>
#include <cctype>
#include <filesystem>

std::string ui::FileIcons::normalizeExtension(std::string extension) {
	if (!extension.empty() && extension.front() == '.')
		extension.erase(0, 1);

	std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character) -> char {
		return static_cast<char>(std::tolower(character));
	});

	return extension;
}

ui::FileIcons::FileIcons(platform::FileSystem& fileSystem, IconCache& icons) : icons_(icons) {
	base::JSONValue root;
	if (!fileSystem.readJsonFile(ICON_TRANSLATION_PATH, root)) {
		LOG_ERROR(CATEGORY_UI, "Failed to read the file icon configuration.");
		return;
	}

	const std::string* folderIcon = root["defaultFolderIcon"].get<std::string>();
	const std::string* fileIcon = root["defaultFileIcon"].get<std::string>();
	const base::JSONValue& entries = root["entries"];
	if (!folderIcon || !fileIcon || !entries.isType(base::JSONType::Array)) {
		LOG_ERROR(CATEGORY_UI, "The file icon configuration needs 'defaultFolderIcon', 'defaultFileIcon' and 'entries'.");
		return;
	}

	this->folderIcon_ = *folderIcon;
	this->defaultFileIcon_ = *fileIcon;

	for (const base::JSONValue& entry : entries.as<base::JSONArray>()) {
		const std::string* icon = entry["icon"].get<std::string>();
		const base::JSONValue& extensions = entry["extensions"];
		if (!icon || !extensions.isType(base::JSONType::Array)) {
			LOG_WARNING(CATEGORY_UI, "Skipping an invalid entry in the file icon configuration.");
			continue;
		}

		for (const base::JSONValue& extension : extensions.as<base::JSONArray>()) {
			if (const std::string* text = extension.get<std::string>())
				this->extensionToIcon_[normalizeExtension(*text)] = *icon;
		}
	}
}

QIcon ui::FileIcons::load(const std::string& virtualPath, int logicalSize) const {
	if (virtualPath.empty())
		return QIcon();

	return this->icons_.icon(virtualPath, logicalSize, QApplication::palette().color(QPalette::Disabled, QPalette::Text));
}

QIcon ui::FileIcons::folder(int logicalSize) const {
	return this->load(this->folderIcon_, logicalSize);
}

QIcon ui::FileIcons::file(const std::string& fileName, int logicalSize) const {
	const auto found = this->extensionToIcon_.find(normalizeExtension(std::filesystem::path(fileName).extension().string()));
	return this->load(found != this->extensionToIcon_.end() ? found->second : this->defaultFileIcon_, logicalSize);
}
