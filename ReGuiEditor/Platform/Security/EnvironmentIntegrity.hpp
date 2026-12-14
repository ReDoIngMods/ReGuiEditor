#pragma once
#include <string>

namespace platform {
	class FileSystem;

	// The Lua environment file decides what scripts can do on this computer, so it is checked against the hash it was built with.
	class EnvironmentIntegrity final {
	public:
		// SHA-256 of Data/Scripts/EnvVars.lua with its line endings as \n. Change it together with the file.
		static constexpr const char* EXPECTED_HASH = "f92bf92769d69f1f3e2d81ed06f5dcdddb8f3085403b22e7038804011310ca9d";
		static constexpr const char* FILE_PATH = "$RGE_DATA/Scripts/EnvVars.lua";

		EnvironmentIntegrity() = delete;

		// False when the file cannot be read or its hash is not EXPECTED_HASH. `actualHash` is the hash that was found, empty when unreadable.
		[[nodiscard]] static bool isIntact(FileSystem& fileSystem, std::string& actualHash);
	};
}
