#include "FileSystem.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Base/Text/PathFormatter.hpp> // VCIC-Excluded

#include <Base/Json/JSONParserResult.hpp>
#include <Base/Json/JSONValue.hpp>

#include <Windows.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string.h>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

bool platform::FileSystem::mount(const std::string& key, const std::filesystem::path& directory) {
	std::unique_lock lock(this->mutex_);

	const auto [_, inserted] = this->mounts_.try_emplace(key, std::filesystem::absolute(directory));
	if (!inserted) {
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to mount '{}': a mount with the same key already exists.", key);
		return false;
	}

	return true;
}

bool platform::FileSystem::unmount(const std::string& key) {
	std::unique_lock lock(this->mutex_);
	if (this->mounts_.erase(key) == 0) {
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to unmount '{}': no mount with that key exists.", key);
		return false;
	}

	return true;
}

std::optional<std::filesystem::path> platform::FileSystem::resolve(const std::filesystem::path& virtualPath) const {
	auto element = virtualPath.begin();
	if (element == virtualPath.end()) {
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to resolve an empty path.");
		return std::nullopt;
	}

	if (virtualPath.is_absolute())
		return virtualPath.lexically_normal().make_preferred();

	const std::string key = element->string();

	std::filesystem::path rest;
	for (++element; element != virtualPath.end(); ++element)
		rest /= *element;

	std::filesystem::path root;
	{
		std::shared_lock lock(this->mutex_);

		const auto found = this->mounts_.find(key);
		if (found == this->mounts_.end()) {
			LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to resolve path '{}': unknown mount '{}'.", virtualPath, key);
			return std::nullopt;
		}

		root = found->second;
	}

	root = root.lexically_normal();
	std::filesystem::path resolved = (root / rest).lexically_normal();

	const std::filesystem::path relative = resolved.lexically_relative(root);
	if (relative.empty() || *relative.begin() == "..") {
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to resolve path '{}': it escapes mount '{}'.", virtualPath, key);
		return std::nullopt;
	}

	return resolved.make_preferred();
}

bool platform::FileSystem::readFile(const std::filesystem::path& path, std::vector<uint8_t>& outputData) {
	const auto resolved = this->resolve(path);
	if (!resolved)
		return false;

	std::ifstream file(*resolved, std::ios::binary | std::ios::ate);
	if (!file)
		return false;

	const std::streamsize size = file.tellg();
	file.seekg(0);

	outputData.resize(static_cast<size_t>(size));
	if (size > 0 && !file.read(reinterpret_cast<char*>(outputData.data()), size)) {
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to read file '{}'.", path);
		return false;
	}

	return true;
}

bool platform::FileSystem::isGameDirectory(const std::filesystem::path& path) {
	constexpr auto GAME_DIRECTORIES = std::to_array<std::string_view>({ "$GAME_DATA", "$SURVIVAL_DATA", "$CHALLENGE_DATA" });

	const std::string text = path.generic_string();
	return std::any_of(GAME_DIRECTORIES.begin(), GAME_DIRECTORIES.end(), [&text](std::string_view directory) -> bool { return text.starts_with(directory); });
}

bool platform::FileSystem::readTextFile(const std::filesystem::path& path, std::string& outputText) {
	std::vector<uint8_t> bytes;
	if (!this->readFile(path, bytes))
		return false;

	constexpr size_t bomSize = 3;
	const bool hasBom = bytes.size() >= bomSize && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF;
	const size_t offset = hasBom ? bomSize : 0;

	outputText.assign(reinterpret_cast<const char*>(bytes.data()) + offset, bytes.size() - offset);
	return true;
}

bool platform::FileSystem::readJsonFile(const std::filesystem::path& path, base::JSONValue& outputValue) {
	std::string text;
	if (!this->readTextFile(path, text))
		return false;

	const base::JSONParserResult parsed = base::JSONValue::parse(text, outputValue);
	if (!parsed) {
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to parse JSON file '{}': {}", path, parsed.createErrorMessage());
		return false;
	}

	return true;
}

std::string platform::FileSystem::getShellTypeName(const std::filesystem::path& path) {
	SHFILEINFOA info{};
	if (SHGetFileInfoA(path.string().c_str(), FILE_ATTRIBUTE_NORMAL, &info, sizeof(info), SHGFI_TYPENAME | SHGFI_USEFILEATTRIBUTES) == 0)
		return path.extension().string();

	return info.szTypeName;
}

bool platform::FileSystem::createDirectory(const std::filesystem::path& path) {
	const auto resolved = this->resolve(path);
	if (!resolved)
		return false;

	std::error_code errorCode;
	const bool created = std::filesystem::create_directory(resolved.value(), errorCode);
	if (errorCode)
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to create the folder '{}': {}", path, errorCode.message());

	return created && !errorCode;
}

bool platform::FileSystem::renamePath(const std::filesystem::path& from, const std::filesystem::path& to) {
	const auto source = this->resolve(from);
	const auto target = this->resolve(to);
	if (!source || !target)
		return false;

	std::error_code errorCode;
	if (std::filesystem::exists(target.value(), errorCode))
		return false;

	std::filesystem::rename(source.value(), target.value(), errorCode);
	if (errorCode)
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to rename '{}': {}", from, errorCode.message());

	return !errorCode;
}

bool platform::FileSystem::moveToRecycleBin(const std::filesystem::path& path) {
	const auto resolved = this->resolve(path);
	if (!resolved)
		return false;

	// The list of names has two terminating zeros.
	std::wstring name = resolved->wstring();
	name.push_back(L'\0');

	SHFILEOPSTRUCTW operation = {};
	operation.wFunc = FO_DELETE;
	operation.pFrom = name.c_str();
	operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
	const int result = SHFileOperationW(&operation);
	if (result != 0 || operation.fAnyOperationsAborted)
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to delete '{}' (code {}).", path, result);

	return result == 0 && !operation.fAnyOperationsAborted;
}

bool platform::FileSystem::listDrives(std::vector<DirectoryEntry>& outputEntries) {
	const DWORD drives = GetLogicalDrives();
	if (drives == 0)
		return false;

	for (int letter = 0; letter < 26; ++letter) {
		if ((drives & (1u << letter)) == 0)
			continue;

		DirectoryEntry listed;
		listed.name = std::string(1, static_cast<char>('A' + letter)) + ":/";
		listed.isDirectory = true;
		listed.typeName = "Drive";
		outputEntries.push_back(std::move(listed));
	}

	return true;
}

bool platform::FileSystem::listDirectory(const std::filesystem::path& directory, std::vector<DirectoryEntry>& outputEntries, bool includeFiles, bool includeDirectories) const {
	const auto resolved = this->resolve(directory);
	if (!resolved)
		return false;

	std::error_code errorCode;
	std::filesystem::directory_iterator iterator(resolved.value(), std::filesystem::directory_options::skip_permission_denied, errorCode);
	if (errorCode)
		return false;

	for (const std::filesystem::directory_entry& entry : iterator) {
		const bool isDirectory = entry.is_directory(errorCode);
		if (isDirectory ? !includeDirectories : !includeFiles)
			continue;

		DirectoryEntry listed;
		listed.name = entry.path().filename().string();
		listed.isDirectory = isDirectory;
		listed.typeName = isDirectory ? "File folder" : getShellTypeName(entry.path());

		const auto writeTime = entry.last_write_time(errorCode);
		if (!errorCode)
			listed.writeTime = std::chrono::system_clock::to_time_t(std::chrono::clock_cast<std::chrono::system_clock>(writeTime));

		if (!isDirectory) {
			const uintmax_t size = entry.file_size(errorCode);
			listed.fileSize = errorCode ? 0 : size;
		}

		outputEntries.push_back(std::move(listed));
	}

	std::sort(outputEntries.begin(), outputEntries.end(), [](const DirectoryEntry& a, const DirectoryEntry& b) {
		if (a.isDirectory != b.isDirectory)
			return a.isDirectory;

		const int comparison = _stricmp(a.name.c_str(), b.name.c_str());
		return comparison != 0 ? comparison < 0 : a.name < b.name;
	});

	return true;
}

bool platform::FileSystem::writeFile(const std::filesystem::path& path, const void* data, size_t size) {
	const auto resolved = this->resolve(path);
	if (!resolved)
		return false;

	std::error_code errorCode;
	std::filesystem::create_directories(resolved->parent_path(), errorCode);
	if (errorCode) {
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to create directories for '{}': {}", path, errorCode.message());
		return false;
	}

	std::ofstream file(resolved.value(), std::ios::binary | std::ios::trunc);
	if (!file || !file.write(static_cast<const char*>(data), static_cast<std::streamsize>(size))) {
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to write file '{}'.", path);
		return false;
	}

	return true;
}

bool platform::FileSystem::exists(const std::filesystem::path& path) {
	const auto resolved = this->resolve(path);
	if (!resolved)
		return false;

	std::error_code errorCode;
	return std::filesystem::exists(resolved.value(), errorCode) && !errorCode;
}

bool platform::FileSystem::getWriteTime(const std::filesystem::path& path, int64_t& outputWriteTime) {
	const auto resolved = this->resolve(path);
	if (!resolved)
		return false;

	std::error_code errorCode;
	const std::filesystem::file_time_type writeTime = std::filesystem::last_write_time(resolved.value(), errorCode);
	if (errorCode) {
		LOG_ERROR(CATEGORY_FILE_SYSTEM, "Failed to read the write time of '{}': {}", path, errorCode.message());
		return false;
	}

	outputWriteTime = static_cast<int64_t>(writeTime.time_since_epoch().count());
	return true;
}
