#pragma once
#include <Base/Json/JSONValue.hpp>

#include <Base/FileSystem/IFileSystem.hpp>

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace platform {
	struct DirectoryEntry {
		std::string name;
		std::string typeName;

		time_t writeTime = 0;
		uint64_t fileSize = 0;

		bool isDirectory = false;
	};

	class FileSystem final : public base::IFileSystem {
		mutable std::shared_mutex mutex_;
		std::unordered_map<std::string, std::filesystem::path> mounts_;

		[[nodiscard]] static std::string getShellTypeName(const std::filesystem::path& path);
	public:
		bool mount(const std::string& key, const std::filesystem::path& directory);
		bool unmount(const std::string& key);

		// Whether the path is inside the game's own files ($GAME_DATA, $SURVIVAL_DATA, $CHALLENGE_DATA), which the editor never writes.
		[[nodiscard]] static bool isGameDirectory(const std::filesystem::path& path);

		[[nodiscard]] std::optional<std::filesystem::path> resolve(const std::filesystem::path& virtualPath) const;

		bool readFile(const std::filesystem::path& path, std::vector<uint8_t>& outputData) override;
		bool writeFile(const std::filesystem::path& path, const void* data, size_t size) override;
		bool exists(const std::filesystem::path& path) override;
		bool getWriteTime(const std::filesystem::path& path, int64_t& outputWriteTime) override;

		[[nodiscard]] bool readTextFile(const std::filesystem::path& path, std::string& outputText);
		[[nodiscard]] bool readJsonFile(const std::filesystem::path& path, base::JSONValue& outputValue);
		// Makes one folder (its parent has to exist). False when it exists or cannot be made.
		[[nodiscard]] bool createDirectory(const std::filesystem::path& path);
		// Renames a file or folder inside its folder.
		[[nodiscard]] bool renamePath(const std::filesystem::path& from, const std::filesystem::path& to);
		// Deletes a file or folder into the recycle bin, so it can be brought back.
		[[nodiscard]] bool moveToRecycleBin(const std::filesystem::path& path);

		// The drives of the computer, as folders named "C:/".
		[[nodiscard]] static bool listDrives(std::vector<DirectoryEntry>& outputEntries);
		[[nodiscard]] bool listDirectory(const std::filesystem::path& directory, std::vector<DirectoryEntry>& outputEntries, bool includeFiles = true, bool includeDirectories = true) const;
	};
}
