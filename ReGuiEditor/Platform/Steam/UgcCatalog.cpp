#include "UgcCatalog.hpp"

#include "UgcMod.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>


#include <Platform/FileSystem/FileSystem.hpp>

#include <Base/Text/PathFormatter.hpp> // VCIC-Excluded

#include <steam/isteamremotestorage.h>
#include <steam/isteamugc.h>
#include <steam/steamtypes.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>


bool platform::UgcCatalog::getInstallPath(PublishedFileId_t fileId, std::filesystem::path& outputPath) const {
	std::array<char, 4096> buffer{};
	if (!SteamUGC()->GetItemInstallInfo(fileId, nullptr, buffer.data(), static_cast<uint32>(buffer.size()), nullptr)) {
		LOG_ERROR(CATEGORY_UGC, "Failed to get the install info of workshop item {}.", fileId);
		return false;
	}

	outputPath = buffer.data();
	return true;
}

void platform::UgcCatalog::onItemInstalled(ItemInstalled_t* callback) {
	std::filesystem::path installPath;
	if (this->getInstallPath(callback->m_nPublishedFileId, installPath))
		(void)this->addMod(installPath, false);
}

void platform::UgcCatalog::onItemUnsubscribed(RemoteStoragePublishedFileUnsubscribed_t* callback) {

	const std::shared_ptr<UgcMod> mod = this->getModByFileId(callback->m_nPublishedFileId);
	if (!mod) {
		LOG_ERROR(CATEGORY_UGC, "Unsubscribed workshop item {} is not loaded.", callback->m_nPublishedFileId);
		return;
	}

	this->fileSystem_.unmount(mod->getContentPath().string());
	std::erase(this->mods_, mod);
}

void platform::UgcCatalog::loadLocalMods() {

	const auto root = this->fileSystem_.resolve("$RGE_USER_DATA/Mods");
	if (!root)
		return;

	std::vector<DirectoryEntry> entries;
	if (!this->fileSystem_.listDirectory(root.value(), entries, false, true))
		return;

	for (const DirectoryEntry& entry : entries)
		(void)this->addMod(root.value() / entry.name, true);
}

uint64_t platform::UgcCatalog::computeLocalFingerprint() const {
	const auto root = this->fileSystem_.resolve("$RGE_USER_DATA/Mods");
	if (!root)
		return 0;

	std::vector<DirectoryEntry> entries;
	if (!this->fileSystem_.listDirectory(root.value(), entries, false, true))
		return 0;

	// Mix in every mod folder: its name, when it last changed and when its description was written.
	uint64_t hash = 1469598103934665603ull;
	const auto mix = [&hash](uint64_t value) -> void {
		hash = (hash ^ value) * 1099511628211ull;
	};

	for (const DirectoryEntry& entry : entries) {
		for (const char character : entry.name)
			mix(static_cast<uint8_t>(character));

		int64_t descriptionTime = 0;
		(void)this->fileSystem_.getWriteTime(root.value() / entry.name / "description.json", descriptionTime);

		mix(static_cast<uint64_t>(entry.writeTime));
		mix(static_cast<uint64_t>(descriptionTime));
	}

	return hash;
}

bool platform::UgcCatalog::hasSourceChanged() const {
	return this->computeLocalFingerprint() != this->localFingerprint_;
}

void platform::UgcCatalog::reload() {
	// Local mods are loaded again from scratch; workshop mods follow Steam's own callbacks.
	std::erase_if(this->mods_, [this](const std::shared_ptr<UgcMod>& mod) -> bool {
		if (!mod->isLocal())
			return false;

		this->fileSystem_.unmount(mod->getContentPath().string());
		return true;
	});

	this->loadLocalMods();
	this->localFingerprint_ = this->computeLocalFingerprint();
	++this->revision_;

	LOG_INFO(CATEGORY_UGC, "Reloaded the local mods; {} mods are loaded.", this->mods_.size());
}

void platform::UgcCatalog::loadWorkshopMods() {
	const uint32 count = SteamUGC()->GetNumSubscribedItems();
	if (count == 0)
		return;

	std::vector<PublishedFileId_t> items(count);
	SteamUGC()->GetSubscribedItems(items.data(), count);

	for (const PublishedFileId_t fileId : items) {
		std::filesystem::path installPath;
		if (this->getInstallPath(fileId, installPath))
			(void)this->addMod(installPath, false);
	}
}

platform::UgcCatalog::~UgcCatalog() {
	this->unregister();
	this->shutdown();
}

bool platform::UgcCatalog::initialize() {
	this->loadLocalMods();
	this->localFingerprint_ = this->computeLocalFingerprint();
	this->loadWorkshopMods();

	this->itemInstalledCallback_.Register(this, &UgcCatalog::onItemInstalled);
	this->itemUnsubscribedCallback_.Register(this, &UgcCatalog::onItemUnsubscribed);

	LOG_INFO(CATEGORY_UGC, "Loaded {} mods.", this->mods_.size());
	return true;
}

void platform::UgcCatalog::shutdown() {
	this->itemInstalledCallback_.Unregister();
	this->itemUnsubscribedCallback_.Unregister();
}

std::shared_ptr<platform::UgcMod> platform::UgcCatalog::addMod(const std::filesystem::path& modPath, bool isLocal) {

	std::shared_ptr<UgcMod> mod = UgcMod::createFromPath(modPath, isLocal);
	if (!mod)
		return nullptr;

	const bool alreadyLoaded = std::any_of(this->mods_.begin(), this->mods_.end(), [&](const std::shared_ptr<UgcMod>& loaded) {
		return loaded->getContentPath() == mod->getContentPath();
	});
	if (alreadyLoaded || !this->fileSystem_.mount(mod->getContentPath().string(), modPath)) {
		LOG_WARNING(CATEGORY_UGC, "The mod '{}' is already loaded.", mod->getContentPath());
		return nullptr;
	}

	this->mods_.push_back(mod);
	return mod;
}

std::shared_ptr<platform::UgcMod> platform::UgcCatalog::getModByFileId(uint64_t fileId) const {
	const auto iterator = std::find_if(this->mods_.begin(), this->mods_.end(), [&](const std::shared_ptr<UgcMod>& mod) -> bool {
		return mod->getFileId() == fileId;
	});

	if (iterator != this->mods_.end())
		return *iterator;

	return nullptr;
}
