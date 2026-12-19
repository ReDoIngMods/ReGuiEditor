#include "LayoutTemplates.hpp"

#include <Base/Json/JSONValue.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Text/PathFormatter.hpp> // VCIC-Excluded

#include <Platform/FileSystem/FileSystem.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

[[nodiscard]] static bool hasExtension(const std::string& name, const char* extension) {
	const std::filesystem::path path(name);
	std::string actual = path.extension().string();
	std::transform(actual.begin(), actual.end(), actual.begin(), [](unsigned char character) -> char { return static_cast<char>(std::tolower(character)); });
	return actual == extension;
}

void editor::LayoutTemplates::collectFrom(platform::FileSystem& fileSystem, const std::string& directory, const std::string& source, std::vector<LayoutTemplate>& output) {
	std::vector<platform::DirectoryEntry> entries;
	if (!fileSystem.listDirectory(directory, entries, true, false))
		return;

	std::vector<LayoutTemplate> found;
	for (const platform::DirectoryEntry& entry : entries) {
		if (!hasExtension(entry.name, EXTENSION))
			continue;

		const std::filesystem::path path = std::filesystem::path(directory) / entry.name;

		base::JSONValue document;
		if (!fileSystem.readJsonFile(path, document) || !document["data"].get<base::JSONArray>()) {
			LOG_WARNING(CATEGORY_LAYOUT, "The template {} is not a layout and is left out.", path);
			continue;
		}

		LayoutTemplate layoutTemplate;
		layoutTemplate.path = path;
		layoutTemplate.source = source;
		layoutTemplate.name = std::filesystem::path(entry.name).stem().string();

		if (const std::string* name = document["metadata"]["name"].get<std::string>(); name && !name->empty())
			layoutTemplate.name = *name;

		if (const std::string* description = document["metadata"]["description"].get<std::string>())
			layoutTemplate.description = *description;

		found.push_back(std::move(layoutTemplate));
	}

	std::sort(found.begin(), found.end(), [](const LayoutTemplate& left, const LayoutTemplate& right) -> bool { return left.name < right.name; });
	output.insert(output.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
}

std::vector<editor::LayoutTemplate> editor::LayoutTemplates::collect(platform::FileSystem& fileSystem, const std::vector<AddonSource>& addons) {
	std::vector<LayoutTemplate> templates;
	collectFrom(fileSystem, BUILT_IN_DIRECTORY, "Built-in", templates);

	for (const AddonSource& addon : addons)
		collectFrom(fileSystem, addon.contentPath + ADDON_DIRECTORY, addon.name, templates);

	return templates;
}
