#include "Uuid.hpp"

#include <Windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")

#include <algorithm>
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>

bool base::Uuid::sha1(const std::string& message, std::array<uint8_t, 20>& digest) {
	return BCRYPT_SUCCESS(BCryptHash(BCRYPT_SHA1_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(message.data())), static_cast<ULONG>(message.size()), digest.data(), static_cast<ULONG>(digest.size())));
}

base::Uuid base::Uuid::generateRandom() {
	static thread_local std::mt19937_64 generator{ std::random_device{}() };

	Uuid result;
	for (uint8_t& byte : result.bytes)
		byte = static_cast<uint8_t>(generator() & 0xFF);

	result.bytes[6] = (result.bytes[6] & 0x0F) | 0x40;
	result.bytes[8] = (result.bytes[8] & 0x3F) | 0x80;
	return result;
}

base::Uuid base::Uuid::generateNamed(const base::Uuid& uuidNamespace, std::string_view name) {
	std::string message(reinterpret_cast<const char*>(uuidNamespace.bytes.data()), uuidNamespace.bytes.size());
	message.append(name);

	std::array<uint8_t, 20> digest{};
	if (!sha1(message, digest))
		return {};

	Uuid result;
	std::copy_n(digest.begin(), result.bytes.size(), result.bytes.begin());

	result.bytes[6] = (result.bytes[6] & 0x0F) | 0x50;
	result.bytes[8] = (result.bytes[8] & 0x3F) | 0x80;
	return result;
}
