#pragma once
#include <string>
#include <string_view>

namespace base {
	class Sha256 final {
	public:
		Sha256() = delete;

		// The digest as 64 lower case hex digits. Empty when the system could not hash.
		[[nodiscard]] static std::string hashHex(std::string_view data);
	};
}
