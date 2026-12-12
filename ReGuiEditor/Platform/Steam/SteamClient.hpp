#pragma once
#include <cstdint>
#include <filesystem>

namespace platform {
	class SteamClient final {
		std::filesystem::path installDirectory_;
		uint64_t steamId_ = 0;

		bool initialized_ = false;
	public:
		SteamClient() = default;
		~SteamClient();

		SteamClient(const SteamClient&) = delete;
		SteamClient& operator=(const SteamClient&) = delete;

		[[nodiscard]] bool initialize();
		void runCallbacks();
		void shutdown();

		[[nodiscard]] const std::filesystem::path& getInstallDirectory() const { return this->installDirectory_; }
		[[nodiscard]] uint64_t getSteamId() const { return this->steamId_; }
	};
}
