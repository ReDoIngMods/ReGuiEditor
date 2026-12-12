#pragma once
#include "Configuration.hpp"

namespace platform {
	class FileSystem;

	class Config final {
		static constexpr const char* CONFIG_PATH = "$RGE_USER_DATA/ReGuiEditor/config.json";

		FileSystem& fileSystem_;
		Configuration config_;
	public:
		explicit Config(FileSystem& fileSystem) : fileSystem_(fileSystem) {}

		// Loads the config file; writes the defaults when the file does not exist.
		[[nodiscard]] bool initialize();

		[[nodiscard]] const Configuration& get() const { return this->config_; }

		// For the settings window: change what you need, then save.
		[[nodiscard]] Configuration& edit() { return this->config_; }
		bool save();
	};
}
