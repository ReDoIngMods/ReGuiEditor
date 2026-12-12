#include "LuaScriptWatcher.hpp"

#include <Platform/FileSystem/FileSystem.hpp>

#include <cstdint>
#include <string>
#include <vector>



void scripting::LuaScriptWatcher::watchFile(const std::string& path) {
	const std::scoped_lock lock(this->mutex_);

	int64_t writeTime = 0;
	if (!this->fileSystem_.getWriteTime(path, writeTime))
		writeTime = 0;

	LuaScriptWatcher::WatchedFile& watched = this->files_[path];
	watched.known = writeTime;
	watched.candidate = writeTime;
}

std::vector<std::string> scripting::LuaScriptWatcher::collectChangedFiles() {
	const std::scoped_lock lock(this->mutex_);

	std::vector<std::string> changed;

	for (auto& [path, watched] : this->files_) {
		int64_t writeTime = 0;
		if (!this->fileSystem_.getWriteTime(path, writeTime) || writeTime == watched.known) {
			watched.candidate = watched.known;
			continue;
		}

		if (writeTime != watched.candidate) {
			watched.candidate = writeTime;
			continue;
		}

		watched.known = writeTime;
		changed.push_back(path);
	}

	return changed;
}

void scripting::LuaScriptWatcher::clearFiles() {
	const std::scoped_lock lock(this->mutex_);
	this->files_.clear();
}

bool scripting::LuaScriptWatcher::hasChanges() const {
	const std::scoped_lock lock(this->mutex_);

	for (const auto& [path, watched] : this->files_) {
		int64_t writeTime = 0;
		if (this->fileSystem_.getWriteTime(path, writeTime) && writeTime != watched.known)
			return true;
	}

	return false;
}
