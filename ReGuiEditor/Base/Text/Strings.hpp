#pragma once
#include <string>
#include <string_view>

namespace base {
	std::wstring toWideString(const std::string& str);
	std::string toUtf8(std::wstring_view str);
}
