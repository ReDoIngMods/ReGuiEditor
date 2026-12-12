#include "ResolutionManager.hpp"

#include "DataManager.hpp"

#include <Base/Json/JSONFwd.hpp>
#include <Base/Json/JSONValue.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <MyGui/MyGUI_IResource.h>
#include <MyGui/MyGUI_ResourceManager.h>

#include <cstdint>
#include <format>
#include <string>
#include <unordered_set>

bool gamegui::ResolutionManager::initialize() {
	base::JSONValue root;
	if (!this->fileSystem_.readJsonFile(RESOLUTIONS_PATH, root))
		return false;

	const base::JSONValue& resolutionList = root["resolutionList"];
	const base::JSONValue& resourceList = root["resources"];
	if (!resolutionList.isType(base::JSONType::Array) || !resourceList.isType(base::JSONType::Array)) {
		LOG_ERROR(CATEGORY_GUI, "Invalid format in guiResolutions.json: 'resolutionList' and 'resources' must be arrays.");
		return false;
	}

	this->resolutions_.clear();
	for (const base::JSONValue& entry : resolutionList.as<base::JSONArray>()) {
		const int width = entry["w"].getOr(0);
		const int height = entry["h"].getOr(0);
		const std::string folder = entry["folder"].getOr<std::string>("");
		if (width <= 0 || height <= 0 || folder.empty()) {
			LOG_WARNING(CATEGORY_GUI, "Skipping an invalid resolution entry in guiResolutions.json.");
			continue;
		}

		this->resolutions_.emplace_back(static_cast<uint32_t>(width), static_cast<uint32_t>(height), folder);
	}

	this->resources_.clear();
	for (const base::JSONValue& entry : resourceList.as<base::JSONArray>()) {
		if (const std::string* path = entry.get<std::string>())
			this->resources_.emplace_back(*path);
		else
			LOG_WARNING(CATEGORY_GUI, "Skipping an invalid resource entry in guiResolutions.json.");
	}

	return true;
}

bool gamegui::ResolutionManager::setResolution(uint32_t width, uint32_t height) {
	const ResolutionManager::Resolution* best = nullptr;
	for (const ResolutionManager::Resolution& candidate : this->resolutions_) {
		if (candidate.width <= width && candidate.height <= height && (!best || candidate.width > best->width || candidate.height > best->height))
			best = &candidate;
	}

	if (!best) {
		LOG_WARNING(CATEGORY_GUI, "No suitable resolution found for {}x{}.", width, height);
		return false;
	}

	if (this->resolution_ == best)
		return true;

	MyGUI::ResourceManager& resourceManager = MyGUI::ResourceManager::getInstance();
	for (const MyGUI::IResourcePtr& resource : this->loadedResources_)
		resourceManager.removeResource(resource);

	this->loadedResources_.clear();

	if (this->resolution_)
		this->dataManager_.removeSearchDirectory(this->resolution_->folder.generic_string());

	this->resolution_ = best;
	this->dataManager_.addSearchDirectory(best->folder.generic_string(), true);

	std::unordered_set<std::string> existingNames;
	for (MyGUI::ResourceManager::EnumeratorPtr enumerator = resourceManager.getEnumerator(); enumerator.next();)
		existingNames.insert(enumerator.current().first);

	for (const std::string& resourcePath : this->resources_) {
		const std::string fullPath = (best->folder / resourcePath).generic_string();

		if (this->status_)
			this->status_(std::format("Loading resource: {}", fullPath));

		LOG_INFO(CATEGORY_GUI, "Loading resource: {}", fullPath);
		if (!resourceManager.load(fullPath))
			LOG_WARNING(CATEGORY_GUI, "Failed to load resource: {}", fullPath);
	}

	for (MyGUI::ResourceManager::EnumeratorPtr enumerator = resourceManager.getEnumerator(); enumerator.next();) {
		if (!existingNames.contains(enumerator.current().first))
			this->loadedResources_.push_back(enumerator.current().second);
	}

	return true;
}
