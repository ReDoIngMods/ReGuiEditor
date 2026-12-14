#include "Sha256.hpp"

#include <Windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")

#include <array>
#include <cstdint>

std::string base::Sha256::hashHex(std::string_view data) {
	std::array<uint8_t, 32> digest = {};
	if (!BCRYPT_SUCCESS(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())), static_cast<ULONG>(data.size()), digest.data(), static_cast<ULONG>(digest.size()))))
		return {};

	constexpr char DIGITS[] = "0123456789abcdef";

	std::string hex;
	hex.reserve(digest.size() * 2);
	for (const uint8_t byte : digest) {
		hex.push_back(DIGITS[byte >> 4]);
		hex.push_back(DIGITS[byte & 0x0F]);
	}

	return hex;
}
