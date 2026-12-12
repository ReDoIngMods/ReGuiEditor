#pragma once
#include <Base/Uuid/Uuid.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace platform {
	enum class UgcModType : uint16_t {
		Blueprint,
		BlocksAndParts,
		Tile,
		World,
		TerrainAssets,
		ChallengePack,
		ChallengeLevel,
		CustomGame,

		Unknown
	};

	enum class UgcModVersion : uint16_t {
		PreSurvival = 0,
		Survival = 1,
		DrillingThunder = 2
	};

	[[nodiscard]] const char* ugcModTypeToString(UgcModType type);
	[[nodiscard]] UgcModType stringToUgcModType(std::string_view text);
	[[nodiscard]] const char* ugcModVersionToString(UgcModVersion version);

	class UgcMod {
		UgcModType type_ = UgcModType::Unknown;
		UgcModVersion version_ = UgcModVersion::PreSurvival;
		bool isLocal_ = false;

		std::string name_;
		std::filesystem::path contentPath_;
		std::filesystem::path thumbnailPath_;

		base::Uuid localId_;
		uint64_t fileId_ = 0;
	public:
		[[nodiscard]] UgcModType getType() const { return this->type_; }
		[[nodiscard]] UgcModVersion getVersion() const { return this->version_; }
		[[nodiscard]] bool isLocal() const { return this->isLocal_; }

		[[nodiscard]] const std::string& getName() const { return this->name_; }
		[[nodiscard]] const std::filesystem::path& getContentPath() const { return this->contentPath_; }
		[[nodiscard]] const std::filesystem::path& getThumbnailPath() const { return this->thumbnailPath_; }

		[[nodiscard]] const base::Uuid& getLocalId() const { return this->localId_; }
		[[nodiscard]] uint64_t getFileId() const { return this->fileId_; }

		[[nodiscard]] bool isOutdated() const { return this->version_ < UgcModVersion::DrillingThunder; } // Mods older than Drilling Thunder have no JsonGui support.

		[[nodiscard]] static std::shared_ptr<UgcMod> createFromPath(const std::filesystem::path& modPath, bool isLocal);
	};
}
