#pragma once
#include <Base/Text/Strings.hpp>

#include <filesystem>
#include <format>
#include <string>

// C++20 cannot format a std::filesystem::path; this prints it as UTF-8 so "{}" works with paths.
template <>
struct std::formatter<std::filesystem::path> : std::formatter<std::string> {
	auto format(const std::filesystem::path& path, std::format_context& context) const {
		return std::formatter<std::string>::format(base::toUtf8(path.wstring()), context);
	}
};
