#include "ResourceCatalog.hpp"

#include "../Content/DataManager.hpp"
#include "../Fonts/FontManager.hpp"
#include "../Fonts/FreeTypeFont.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_IFont.h>
#include <MyGui/MyGUI_IResource.h>
#include <MyGui/MyGUI_ResourceLayout.h>
#include <MyGui/MyGUI_ResourceManager.h>
#include <MyGui/MyGUI_ResourceSkin.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace {
	std::set<std::string> currentNames() {
		std::set<std::string> names;
		MyGUI::ResourceManager& resourceManager = MyGUI::ResourceManager::getInstance();
		for (MyGUI::ResourceManager::EnumeratorPtr enumerator = resourceManager.getEnumerator(); enumerator.next();)
			names.insert(enumerator.current().first);

		return names;
	}

	std::string folderOf(const std::string& path) {
		const size_t slash = path.find_last_of("/\\");
		return slash == std::string::npos ? std::string() : path.substr(0, slash);
	}
}

void gamegui::ResourceCatalog::claimNewResources(const std::set<std::string>& before, const std::string& source) {
	for (const std::string& name : currentNames()) {
		if (!before.contains(name))
			this->sourceOfName_[name] = source;
	}
}

bool gamegui::ResourceCatalog::load(const std::string& path, const std::string& source) {
	std::string text;
	if (!this->fileSystem_.readTextFile(path, text)) {
		LOG_ERROR(CATEGORY_GUI, "Resources of '{}': the file '{}' could not be read.", source, path);
		return false;
	}

	LoadedFile file;
	file.path = path;
	file.folder = folderOf(path);
	file.isFontFile = text.find(FONT_RESOURCE_TYPE) != std::string::npos;

	// A font file names its fonts by file name only; they are found in the folder of the resource file.
	if (!file.folder.empty())
		this->dataManager_.addSearchDirectory(file.folder, true);

	const std::set<std::string> before = currentNames();

	bool isLoaded = false;
	if (file.isFontFile) {
		isLoaded = this->fontManager_.addFontXml(path);
	} else {
		try {
			isLoaded = MyGUI::ResourceManager::getInstance().load(path);
		} catch (const MyGUI::Exception& exception) {
			LOG_ERROR(CATEGORY_GUI, "Resources of '{}': '{}' failed to load: {}", source, path, exception.getFullDescription());
		}
	}

	if (!isLoaded) {
		if (!file.folder.empty())
			this->dataManager_.removeSearchDirectory(file.folder);

		return false;
	}

	this->claimNewResources(before, source);
	this->filesBySource_[source].push_back(std::move(file));
	return true;
}

void gamegui::ResourceCatalog::unload(const std::string& source) {
	const auto files = this->filesBySource_.find(source);
	if (files == this->filesBySource_.end())
		return;

	for (const LoadedFile& file : files->second) {
		if (file.isFontFile)
			this->fontManager_.removeFontXml(file.path);

		if (!file.folder.empty())
			this->dataManager_.removeSearchDirectory(file.folder);
	}

	MyGUI::ResourceManager& resourceManager = MyGUI::ResourceManager::getInstance();
	for (auto name = this->sourceOfName_.begin(); name != this->sourceOfName_.end();) {
		if (name->second == source) {
			resourceManager.removeByName(name->first);
			name = this->sourceOfName_.erase(name);
		} else {
			++name;
		}
	}

	this->filesBySource_.erase(files);
}

void gamegui::ResourceCatalog::scanFolder(const std::string& folder) {
	const std::optional<std::filesystem::path> root = this->fileSystem_.resolve(folder);
	if (!root) {
		LOG_WARNING(CATEGORY_GUI, "Resources: the folder '{}' of layouts was not found.", folder);
		return;
	}

	// <Widget type="Button" skin="Name" ...> in any order of the attributes.
	static const std::regex WIDGET_TAG(R"re(<Widget\s[^>]*>)re");
	static const std::regex TYPE_ATTRIBUTE(R"re(\btype="([^"]+)")re");
	static const std::regex SKIN_ATTRIBUTE(R"re(\bskin="([^"]+)")re");

	std::error_code error;
	for (std::filesystem::recursive_directory_iterator entry(*root, std::filesystem::directory_options::skip_permission_denied, error), end; !error && entry != end; entry.increment(error)) {
		if (!entry->is_regular_file(error) || entry->path().extension() != ".layout")
			continue;

		std::ifstream stream(entry->path(), std::ios::binary);
		std::stringstream buffer;
		buffer << stream.rdbuf();
		const std::string text = buffer.str();

		for (std::sregex_iterator tag(text.begin(), text.end(), WIDGET_TAG), tagEnd; tag != tagEnd; ++tag) {
			const std::string content = tag->str();
			std::smatch type;
			std::smatch skin;
			if (std::regex_search(content, type, TYPE_ATTRIBUTE) && std::regex_search(content, skin, SKIN_ATTRIBUTE))
				this->typesBySkin_[skin[1]].insert(type[1]);
		}
	}
}

void gamegui::ResourceCatalog::scanLayouts() {
	if (this->hasScannedLayouts_)
		return;

	this->hasScannedLayouts_ = true;

	for (const char* folder : { "$GAME_DATA/Gui", "$SURVIVAL_DATA/Gui", "$CHALLENGE_DATA/Gui" })
		this->scanFolder(folder);

	LOG_INFO(CATEGORY_GUI, "Resources: the game's layouts use {} skins.", this->typesBySkin_.size());
}

std::vector<gamegui::SkinInfo> gamegui::ResourceCatalog::getSkins() {
	this->scanLayouts();

	std::vector<SkinInfo> skins;
	MyGUI::ResourceManager& resourceManager = MyGUI::ResourceManager::getInstance();
	for (MyGUI::ResourceManager::EnumeratorPtr enumerator = resourceManager.getEnumerator(); enumerator.next();) {
		// A template (a skin of a widget with parts, like Button) is a ResourceLayout; the layouts the game loaded are named after their file.
		const std::string& name = enumerator.current().first;
		const bool isSkin = enumerator.current().second->castType<MyGUI::ResourceSkin>(false) != nullptr;
		const bool isTemplate = enumerator.current().second->castType<MyGUI::ResourceLayout>(false) != nullptr && name.find('.') == std::string::npos && name.find('/') == std::string::npos;
		if (!isSkin && !isTemplate)
			continue;

		SkinInfo& info = skins.emplace_back();
		info.name = enumerator.current().first;
		info.isTemplate = !isSkin;
		if (const MyGUI::ResourceSkin* skin = enumerator.current().second->castType<MyGUI::ResourceSkin>(false)) {
			info.texture = skin->getTextureName();
			info.width = skin->getSize().width;
			info.height = skin->getSize().height;
			info.partCount = static_cast<int>(skin->getBasisInfo().size());
			info.stateCount = static_cast<int>(skin->getStateInfo().size());
		}

		const auto source = this->sourceOfName_.find(info.name);
		info.source = source != this->sourceOfName_.end() ? source->second : GAME_SOURCE;

		if (const auto types = this->typesBySkin_.find(info.name); types != this->typesBySkin_.end())
			info.widgetTypes.assign(types->second.begin(), types->second.end());
	}

	return skins;
}

std::vector<gamegui::FontInfo> gamegui::ResourceCatalog::getFonts() const {
	std::vector<FontInfo> fonts;
	MyGUI::ResourceManager& resourceManager = MyGUI::ResourceManager::getInstance();
	for (MyGUI::ResourceManager::EnumeratorPtr enumerator = resourceManager.getEnumerator(); enumerator.next();) {
		if (!enumerator.current().second->castType<MyGUI::IFont>(false))
			continue;

		FontInfo& info = fonts.emplace_back();
		info.name = enumerator.current().first;

		if (const FreeTypeFont* font = enumerator.current().second->castType<FreeTypeFont>(false)) {
			info.file = font->getProperties().source;
			info.size = font->getProperties().size;
			info.letterSpacing = font->getProperties().letterSpacing;
		}

		const FontCharset charset = this->fontManager_.getCharset(info.name);
		info.hasAllCharacters = charset.allowAll;
		if (!charset.allowAll) {
			// The code points as text. What is drawn on the screen is all there is of them, so unprintable ones are left out.
			for (const uint32_t codepoint : charset.codePoints) {
				if (codepoint < 0x20 || (codepoint >= 0x7F && codepoint < 0xA0))
					continue;

				if (codepoint < 0x80) {
					info.characters += static_cast<char>(codepoint);
				} else if (codepoint < 0x800) {
					info.characters += static_cast<char>(0xC0 | (codepoint >> 6));
					info.characters += static_cast<char>(0x80 | (codepoint & 0x3F));
				} else if (codepoint < 0x10000) {
					info.characters += static_cast<char>(0xE0 | (codepoint >> 12));
					info.characters += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
					info.characters += static_cast<char>(0x80 | (codepoint & 0x3F));
				} else {
					info.characters += static_cast<char>(0xF0 | (codepoint >> 18));
					info.characters += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
					info.characters += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
					info.characters += static_cast<char>(0x80 | (codepoint & 0x3F));
				}
			}
		}

		const auto source = this->sourceOfName_.find(info.name);
		info.source = source != this->sourceOfName_.end() ? source->second : GAME_SOURCE;
	}

	return fonts;
}

std::vector<std::array<int, 4>> gamegui::ResourceCatalog::getSkinParts(const std::string& name, int width, int height) const {
	std::vector<std::array<int, 4>> parts;

	MyGUI::IResource* resource = MyGUI::ResourceManager::getInstance().getByName(name, false);
	const MyGUI::ResourceSkin* skin = resource ? resource->castType<MyGUI::ResourceSkin>(false) : nullptr;
	if (!skin)
		return parts;

	const int deltaWidth = width - skin->getSize().width;
	const int deltaHeight = height - skin->getSize().height;

	// What a widget does to the pieces of its skin when it is resized: a stretching piece grows, one on the far side moves, a centred one stays in the middle.
	for (const MyGUI::SubWidgetInfo& part : skin->getBasisInfo()) {
		MyGUI::IntCoord coord = part.coord;
		if (part.align.isHStretch())
			coord.width += deltaWidth;
		else if (part.align.isRight())
			coord.left += deltaWidth;
		else if (part.align.isHCenter())
			coord.left += deltaWidth / 2;

		if (part.align.isVStretch())
			coord.height += deltaHeight;
		else if (part.align.isBottom())
			coord.top += deltaHeight;
		else if (part.align.isVCenter())
			coord.top += deltaHeight / 2;

		parts.push_back({ coord.left, coord.top, coord.width, coord.height });
	}

	return parts;
}
