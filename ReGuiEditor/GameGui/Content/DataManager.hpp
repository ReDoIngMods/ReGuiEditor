#pragma once
#include "DataFileIndex.hpp"

#include <MyGui/MyGUI_DataManager.h>
#include <MyGui/MyGUI_IDataStream.h>
#include <MyGui/MyGUI_Types.h>

#include <string>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	class DataManager final : public MyGUI::DataManager {
		struct SearchDirectory {
			std::string path;
			bool recursive;
		};

		platform::FileSystem& fileSystem_;

		mutable DataFileIndex dataFileIndex_;
		std::vector<DataManager::SearchDirectory> searchDirectories_;

		mutable std::string lastPath_;
		mutable MyGUI::VectorString lastNames_;

		std::vector<DataFileIndex::SearchFolder> resolveSearchFolders() const;
		bool executeLookup(bool forceRebuild, const std::string& pattern, std::string& path) const;
	public:
		explicit DataManager(platform::FileSystem& fileSystem) : fileSystem_(fileSystem) {}

		MyGUI::IDataStream* getData(const std::string& name) const override;
		void freeData(MyGUI::IDataStream* data) override { delete data; }

		bool isDataExist(const std::string& name) const override;
		const MyGUI::VectorString& getDataListNames(const std::string& pattern) const override;
		const std::string& getDataPath(const std::string& name) const override;

		void addSearchDirectory(const std::string& path, bool recursive = false);
		void removeSearchDirectory(const std::string& path);
	};
}
