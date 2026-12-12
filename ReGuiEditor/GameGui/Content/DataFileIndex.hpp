#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace gamegui {
	class DataFileIndex {
	public:
		struct Entry {
			std::string name;
			std::filesystem::path relativePath;
		};

		struct Directory {
			std::filesystem::path configuredPath;
			std::vector<Entry> files;
		};

	private:
		std::vector<Directory> directories_;
		bool initialized_ = false;

		template<typename Iterator>
		static void forEachFile(const std::filesystem::path& basePath, Directory& directory);
	public:
		struct SearchFolder {
			std::filesystem::path configuredPath;
			std::filesystem::path resolvedPath;

			bool recursive = false;
		};

		void update(const std::vector<SearchFolder>& folders, bool forceRebuild);

		[[nodiscard]] bool findFirst(const std::string& pattern, std::string& path) const;

		void collectNames(const std::string& pattern, std::vector<std::string>& names) const;
	};
}
