#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

namespace base {
	class IFileSystem {
	public:
		virtual ~IFileSystem() = default;

		[[nodiscard]] virtual bool readFile(const std::filesystem::path& path, std::vector<uint8_t>& outputData) = 0;
		[[nodiscard]] virtual bool writeFile(const std::filesystem::path& path, const void* data, size_t size) = 0;
		[[nodiscard]] virtual bool exists(const std::filesystem::path& path) = 0;
		[[nodiscard]] virtual bool getWriteTime(const std::filesystem::path& path, int64_t& outputWriteTime) = 0;
	};
}
