#include "FontCharset.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <MyGui/MyGUI_LanguageManager.h>
#include <MyGui/MyGUI_UString.h>

#include <cstdint>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

std::string gamegui::FontCharsetRules::decodeXmlEntities(std::string text) {
	constexpr std::pair<std::string_view, char> ENTITIES[] = { { "&quot;", '"' }, { "&apos;", '\'' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&amp;", '&' } };

	for (const auto& [entity, character] : ENTITIES) {
		for (size_t position = text.find(entity); position != std::string::npos; position = text.find(entity, position + 1))
			text.replace(position, entity.size(), 1, character);
	}

	return text;
}

void gamegui::FontCharsetRules::addText(const MyGUI::UString& text, FontCharset& charset) {
	for (const MyGUI::UString::unicode_char character : text.asUTF32()) {
		if (character >= 0x20)
			charset.codePoints.insert(character);
	}
}

bool gamegui::FontCharsetRules::load(const std::string& path, platform::FileSystem& fileSystem) {
	std::vector<uint8_t> bytes;
	if (!fileSystem.readFile(path, bytes)) {
		LOG_ERROR(CATEGORY_GUI, "Failed to read the font charset rules '{}'.", path);
		return false;
	}

	const std::string text(bytes.begin(), bytes.end());
	const std::regex token(R"re(<Font\s+name="([^"]*)"\s*>|<Data\s+type="([^"]*)"\s+value="([^"]*)"\s*/>)re");

	this->rules_.clear();
	Rule* current = nullptr;
	for (std::sregex_iterator iterator(text.begin(), text.end(), token), end; iterator != end; ++iterator) {
		const std::smatch& match = *iterator;
		if (match[1].matched) {
			current = &this->rules_[match[1].str()];
			continue;
		}

		if (!current)
			continue;

		const std::string type = match[2].str();
		const std::string value = decodeXmlEntities(match[3].str());
		if (type == "Override")
			current->allowAll = value == "Allow all";
		else if (type == "String")
			current->literals.push_back(value);
		else if (type == "Tag")
			current->tags.push_back(value);
		else
			LOG_WARNING(CATEGORY_GUI, "Unknown font charset rule type '{}'.", type);
	}

	return true;
}

gamegui::FontCharset gamegui::FontCharsetRules::resolve(const std::string& fontName) const {
	FontCharset charset;
	for (const auto& [first, last] : BASELINE_RANGES) {
		for (uint32_t codePoint = first; codePoint <= last; ++codePoint)
			charset.codePoints.insert(codePoint);
	}

	const auto rule = this->rules_.find(fontName);
	if (rule == this->rules_.end())
		return charset;

	charset.allowAll = rule->second.allowAll;
	for (const std::string& literal : rule->second.literals)
		addText(MyGUI::UString(literal), charset);

	MyGUI::LanguageManager& languageManager = MyGUI::LanguageManager::getInstance();
	for (const std::string& tag : rule->second.tags)
		addText(languageManager.replaceTags("#{" + tag + "}"), charset);

	return charset;
}
