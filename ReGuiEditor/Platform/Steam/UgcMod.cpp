#include "UgcMod.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Base/Uuid/Uuid.hpp>

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONParserResult.hpp>
#include <Base/Json/JSONValue.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>


constexpr const char* MISSING_THUMBNAIL_PATH = "$RGE_DATA/Images/thumbnail_missing.jpg";

constexpr auto TYPE_NAMES = std::to_array<std::pair<platform::UgcModType, const char*>>({
	{ platform::UgcModType::Blueprint,      "Blueprint" },
	{ platform::UgcModType::BlocksAndParts, "Blocks and Parts" },
	{ platform::UgcModType::Tile,           "Tile" },
	{ platform::UgcModType::World,          "World" },
	{ platform::UgcModType::TerrainAssets,  "Terrain Assets" },
	{ platform::UgcModType::ChallengePack,  "Challenge Pack" },
	{ platform::UgcModType::ChallengeLevel, "Challenge Level" },
	{ platform::UgcModType::CustomGame,     "Custom Game" }
});

const char* platform::ugcModTypeToString(platform::UgcModType type) {
	for (const auto& [entryType, entryName] : TYPE_NAMES) {
		if (entryType == type)
			return entryName;
	}

	return "Unknown";
}

platform::UgcModType platform::stringToUgcModType(std::string_view text) {
	for (const auto& [entryType, entryName] : TYPE_NAMES) {
		if (entryName == text)
			return entryType;
	}

	return platform::UgcModType::Unknown;
}

const char* platform::ugcModVersionToString(platform::UgcModVersion version) {
	switch (version) {
	case platform::UgcModVersion::PreSurvival: return "Pre-Survival";
	case platform::UgcModVersion::Survival: return "Survival";
	case platform::UgcModVersion::DrillingThunder: return "Drilling Thunder";
	default: return "Unknown Version";
	}
}

static std::string findThumbnailFilename(const std::filesystem::path& modPath, const std::string& modName) {
	std::error_code errorCode;
	for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(modPath, errorCode)) {
		if (!entry.is_regular_file(errorCode))
			continue;

		const std::string filename = entry.path().filename().string();
		if (filename.starts_with("preview") || filename.starts_with("icon") || filename.starts_with(modName))
			return filename;
	}

	return {};
}

std::shared_ptr<platform::UgcMod> platform::UgcMod::createFromPath(const std::filesystem::path& modPath, bool isLocal) {
	const std::string pathText = modPath.string();

	std::ifstream file(modPath / "description.json", std::ios::binary);
	if (!file) {
		LOG_WARNING(CATEGORY_UGC, "Failed to read description.json of the mod at '{}'.", pathText);
		return nullptr;
	}

	std::ostringstream content;
	content << file.rdbuf();

	std::string text = content.str();
	if (text.starts_with("\xEF\xBB\xBF"))
		text.erase(0, 3);

	base::JSONValue document;
	const base::JSONParserResult parsed = base::JSONValue::parse(text, document);
	if (!parsed || !document.isType(base::JSONType::Object)) {
		LOG_WARNING(CATEGORY_UGC, "description.json of the mod at '{}' is invalid: {}", pathText, parsed ? "not an object" : parsed.createErrorMessage());
		return nullptr;
	}

	const std::string* name = document["name"].get<std::string>();
	const std::string* localIdText = document["localId"].get<std::string>();
	if (!name || !localIdText) {
		LOG_WARNING(CATEGORY_UGC, "description.json of the mod at '{}' is missing 'name' or 'localId'.", pathText);
		return nullptr;
	}

	const std::optional<base::Uuid> localId = base::Uuid::fromString(*localIdText);
	if (!localId) {
		LOG_WARNING(CATEGORY_UGC, "description.json of the mod at '{}' has an invalid 'localId'.", pathText);
		return nullptr;
	}

	UgcModType type = UgcModType::Blueprint;
	if (const std::string* typeText = document["type"].get<std::string>()) {
		type = stringToUgcModType(*typeText);
		if (type == UgcModType::Unknown) {
			LOG_WARNING(CATEGORY_UGC, "description.json of the mod at '{}' has an invalid 'type'.", pathText);
			return nullptr;
		}
	}

	std::shared_ptr<UgcMod> mod = std::make_shared<UgcMod>();
	mod->type_ = type;
	mod->version_ = static_cast<UgcModVersion>(document["version"].getOr(0));
	mod->isLocal_ = isLocal;
	mod->name_ = *name;
	mod->localId_ = *localId;
	mod->contentPath_ = "$CONTENT_" + localId->toString();
	mod->fileId_ = static_cast<uint64_t>(document["fileId"].getOr(0.0));

	const std::string thumbnail = findThumbnailFilename(modPath, *name);
	mod->thumbnailPath_ = thumbnail.empty() ? MISSING_THUMBNAIL_PATH : mod->contentPath_ / thumbnail;
	return mod;
}
