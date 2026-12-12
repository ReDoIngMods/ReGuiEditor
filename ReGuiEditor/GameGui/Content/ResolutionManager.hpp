#pragma once

#include <Base/Status/StatusSink.hpp>

#include <MyGui/MyGUI_IResource.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	class DataManager;

	class ResolutionManager {
		static constexpr const char* RESOLUTIONS_PATH = "$GAME_DATA/Gui/guiResolutions.json";

		struct Resolution {
			uint32_t width;
			uint32_t height;
			std::filesystem::path folder;
		};

		platform::FileSystem& fileSystem_;
		DataManager& dataManager_;
		base::StatusSink status_;

		std::vector<ResolutionManager::Resolution> resolutions_;
		std::vector<std::string> resources_;
		std::vector<MyGUI::IResourcePtr> loadedResources_;

		const ResolutionManager::Resolution* resolution_ = nullptr;
	public:
		ResolutionManager(platform::FileSystem& fileSystem, DataManager& dataManager, base::StatusSink status) : fileSystem_(fileSystem), dataManager_(dataManager), status_(std::move(status)) {}

		[[nodiscard]] bool initialize();
		[[nodiscard]] bool setResolution(uint32_t width, uint32_t height);

		[[nodiscard]] std::vector<std::pair<uint32_t, uint32_t>> getResolutions() const {
			std::vector<std::pair<uint32_t, uint32_t>> result;
			for (const Resolution& resolution : this->resolutions_)
				result.emplace_back(resolution.width, resolution.height);

			return result;
		}

		[[nodiscard]] uint32_t getResolutionWidth() const { return this->resolution_ ? this->resolution_->width : 0; }
		[[nodiscard]] uint32_t getResolutionHeight() const { return this->resolution_ ? this->resolution_->height : 0; }
	};
}
