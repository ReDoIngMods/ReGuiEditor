#include "Strings.hpp" // VCIC-Excluded: Complains about being a unused file... even tho it isn't.

#include <Windows.h>

#include <cstddef>
#include <string>
#include <string_view>

std::wstring base::toWideString(const std::string& str) {
	int neededSize = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), NULL, 0);
	if (neededSize <= 0)
		return L"";

	std::wstring wideStr(neededSize, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), &wideStr[0], neededSize);

	return wideStr;
}

std::string base::toUtf8(std::wstring_view str) {
	int neededSize = WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), NULL, 0, NULL, NULL);
	if (neededSize <= 0)
		return "";

	std::string utf8Str(neededSize, '\0');
	WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), &utf8Str[0], neededSize, NULL, NULL);

	return utf8Str;
}
