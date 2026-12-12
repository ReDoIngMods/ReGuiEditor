#pragma once
#include "UgcMod.hpp"

#include <Base/HotReload/HotReloadable.hpp>

#include <steam/isteamremotestorage.h>
#include <steam/isteamugc.h>
#include <steam/steam_api_common.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace base {
	class HotReloadManager;
}

namespace platform {
	class FileSystem;
	class SteamClient;

	class UgcCatalog final : public base::HotReloadable {
		FileSystem& fileSystem_;
		std::vector<std::shared_ptr<UgcMod>> mods_;

		// Changes whenever the list of mods does, so a view can tell it is out of date.
		uint64_t revision_ = 0;
		// What the local mods folder looked like when it was loaded.
		uint64_t localFingerprint_ = 0;

		[[nodiscard]] uint64_t computeLocalFingerprint() const;

		STEAM_CALLBACK_MANUAL(UgcCatalog, onItemInstalled, ItemInstalled_t, itemInstalledCallback_);
		STEAM_CALLBACK_MANUAL(UgcCatalog, onItemUnsubscribed, RemoteStoragePublishedFileUnsubscribed_t, itemUnsubscribedCallback_);

		void loadLocalMods();
		void loadWorkshopMods();

		bool getInstallPath(PublishedFileId_t fileId, std::filesystem::path& outputPath) const;
	public:
		// Takes the Steam client so the catalog can only be built after Steam is up.
		UgcCatalog(FileSystem& fileSystem, const SteamClient&, base::HotReloadManager& hotReload) : base::HotReloadable(hotReload), fileSystem_(fileSystem) {}
		~UgcCatalog() override;

		UgcCatalog(const UgcCatalog&) = delete;
		UgcCatalog& operator=(const UgcCatalog&) = delete;

		[[nodiscard]] bool initialize();

		// Hot reload: a mod was added, removed or edited in the local mods folder.
		[[nodiscard]] bool hasSourceChanged() const override;
		void reload() override;
		[[nodiscard]] std::string getName() const override { return "Mod list"; }

		[[nodiscard]] uint64_t getRevision() const { return this->revision_; }
		void shutdown();

		std::shared_ptr<UgcMod> addMod(const std::filesystem::path& modPath, bool isLocal);

		[[nodiscard]] const std::vector<std::shared_ptr<UgcMod>>& getMods() const { return this->mods_; }
		[[nodiscard]] std::shared_ptr<UgcMod> getModByFileId(uint64_t fileId) const;
	};
}
