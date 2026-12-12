#include "RecentFiles.hpp"

#include <Platform/Config/Config.hpp>
#include <Platform/Config/Configuration.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

bool editor::RecentFiles::isSamePath(const std::filesystem::path& left, const std::filesystem::path& right) {
	std::string leftText = left.lexically_normal().generic_string();
	std::string rightText = right.lexically_normal().generic_string();

	const auto toLower = [](std::string& text) -> void {
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char character) -> char { return static_cast<char>(std::tolower(character)); });
	};

	toLower(leftText);
	toLower(rightText);
	return leftText == rightText;
}

std::vector<std::filesystem::path> editor::RecentFiles::getEntries() const {
	const std::vector<std::string>& stored = this->config_.get().recentLayouts;
	return std::vector<std::filesystem::path>(stored.begin(), stored.end());
}

void editor::RecentFiles::add(const std::filesystem::path& path) {
	if (path.empty())
		return;

	std::vector<std::string>& stored = this->config_.edit().recentLayouts;
	if (!stored.empty() && isSamePath(stored.front(), path))
		return;

	std::erase_if(stored, [&](const std::string& entry) -> bool { return isSamePath(entry, path); });
	stored.insert(stored.begin(), path.generic_string());
	if (stored.size() > MAX_ENTRIES)
		stored.resize(MAX_ENTRIES);

	(void)this->config_.save();
	this->onChanged.emit();
}

void editor::RecentFiles::remove(const std::filesystem::path& path) {
	std::vector<std::string>& stored = this->config_.edit().recentLayouts;
	const size_t before = stored.size();
	std::erase_if(stored, [&](const std::string& entry) -> bool { return isSamePath(entry, path); });

	if (stored.size() == before)
		return;

	(void)this->config_.save();
	this->onChanged.emit();
}

void editor::RecentFiles::clear() {
	std::vector<std::string>& stored = this->config_.edit().recentLayouts;
	if (stored.empty())
		return;

	stored.clear();
	(void)this->config_.save();
	this->onChanged.emit();
}
