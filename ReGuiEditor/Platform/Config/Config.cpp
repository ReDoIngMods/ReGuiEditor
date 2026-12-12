#include "Config.hpp"

#include "Configuration.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <Base/Json/JSONParserResult.hpp>
#include <Base/Json/JSONValue.hpp>

#include <string>

bool platform::Config::save() {
	const std::string text = this->config_.serialize().dump(true, '\t');
	if (this->fileSystem_.writeFile(CONFIG_PATH, text.data(), text.size()))
		return true;

	LOG_ERROR(CATEGORY_CONFIG, "Failed to save the config file.");
	return false;
}

bool platform::Config::initialize() {
	if (!this->fileSystem_.exists(CONFIG_PATH)) {
		const std::string text = this->config_.serialize().dump(true, '\t');
		if (!this->fileSystem_.writeFile(CONFIG_PATH, text.data(), text.size()))
			LOG_ERROR(CATEGORY_CONFIG, "Failed to save the config file.");

		return true;
	}

	std::string text;
	base::JSONValue document;
	if (!this->fileSystem_.readTextFile(CONFIG_PATH, text)) {
		LOG_WARNING(CATEGORY_CONFIG, "Failed to read the config file. Using defaults.");
		return true;
	}

	const base::JSONParserResult parsed = base::JSONValue::parse(text, document);
	if (!parsed) {
		LOG_WARNING(CATEGORY_CONFIG, "Config file is invalid ({}). Using defaults...", parsed.createErrorMessage());
		return true;
	}

	if (!this->config_.deserialize(document)) {
		LOG_WARNING(CATEGORY_CONFIG, "Config field '{}' is invalid. Using defaults...", this->config_.getFailedKey());

		this->config_ = Configuration();
	}

	return true;
}
