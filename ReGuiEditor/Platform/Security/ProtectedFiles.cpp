#include "ProtectedFiles.hpp"

#include <Base/Hash/Sha256.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <string>

const std::vector<platform::ProtectedFile>& platform::ProtectedFiles::getAll() {
	static const std::vector<ProtectedFile> files = {
		{
			"$RGE_DATA/Scripts/EnvVars.lua",
			"f92bf92769d69f1f3e2d81ed06f5dcdddb8f3085403b22e7038804011310ca9d",
			"Scripts run inside this sandbox, and the file itself has unrestricted access to FFI and os.execute. "
			"A modified copy could let scripts run any code on your computer. It should never be edited."
		}
	};

	return files;
}

std::vector<platform::ProtectedFileViolation> platform::ProtectedFiles::check(FileSystem& fileSystem) {
	std::vector<ProtectedFileViolation> violations;

	for (const ProtectedFile& file : getAll()) {
		ProtectedFileViolation violation{ file.path, file.expectedHash, {}, file.reason };

		std::string content;
		if (fileSystem.readTextFile(file.path, content)) {
			// A checkout may have changed the line endings; the text is what counts.
			std::erase(content, '\r');
			violation.actualHash = base::Sha256::hashHex(content);

			if (violation.actualHash == file.expectedHash)
				continue;
		}

		LOG_ERROR(CATEGORY_GENERAL, "The protected file {} has the hash '{}', not {}.", file.path, violation.actualHash, file.expectedHash);
		violations.push_back(std::move(violation));
	}

	return violations;
}
