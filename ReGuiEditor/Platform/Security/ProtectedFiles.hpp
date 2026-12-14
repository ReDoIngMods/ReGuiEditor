#pragma once
#include <string>
#include <vector>

namespace platform {
	class FileSystem;

	// A file of the editor that nobody should ever edit, and the reason why.
	struct ProtectedFile {
		const char* path;         // Virtual path.
		const char* expectedHash; // SHA-256 of the text with its line endings as \n. Change it together with the file.
		const char* reason;       // What a changed copy can do, in words the user understands.
	};

	// A protected file that is not the one the editor was built with.
	struct ProtectedFileViolation {
		std::string path;
		std::string expectedHash;
		std::string actualHash; // Empty when the file could not be read.
		std::string reason;
	};

	class ProtectedFiles final {
	public:
		ProtectedFiles() = delete;

		[[nodiscard]] static const std::vector<ProtectedFile>& getAll();

		// Every protected file that cannot be read or whose hash is not the expected one.
		[[nodiscard]] static std::vector<ProtectedFileViolation> check(FileSystem& fileSystem);
	};
}
