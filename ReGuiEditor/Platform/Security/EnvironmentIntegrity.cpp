#include "EnvironmentIntegrity.hpp"

#include <Base/Hash/Sha256.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <string>

bool platform::EnvironmentIntegrity::isIntact(FileSystem& fileSystem, std::string& actualHash) {
	actualHash.clear();

	std::string content;
	if (!fileSystem.readTextFile(FILE_PATH, content)) {
		LOG_ERROR(CATEGORY_GENERAL, "The environment file {} could not be read.", FILE_PATH);
		return false;
	}

	// A checkout may have changed the line endings; the text is what counts.
	std::erase(content, '\r');

	actualHash = base::Sha256::hashHex(content);
	if (actualHash != EXPECTED_HASH) {
		LOG_ERROR(CATEGORY_GENERAL, "The environment file {} has the hash {}, not {}.", FILE_PATH, actualHash, EXPECTED_HASH);
		return false;
	}

	return true;
}
