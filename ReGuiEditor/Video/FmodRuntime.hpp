#pragma once
#include <filesystem>
#include <string>

namespace video {
	struct ValidateResult {
		bool loaded = false;
		bool eventFound = false;
		double lengthSeconds = 0.0;
		std::string error;
	};

	// The game's own FMOD, loaded from its install folder when needed: nothing is linked and no FMOD header is included.
	// Used to check a bank the writer made and to play a soundtrack in the converter dialog.
	class FmodRuntime final {
		struct Api;

		std::filesystem::path installDirectory_;
		void* studioDll_ = nullptr;
		void* coreDll_ = nullptr;
		Api* api_ = nullptr;
		unsigned int headerVersion_ = 0;
		std::string loadError_;

		// The preview: a Studio system with the default output and one playing sound.
		void* previewSystem_ = nullptr;
		void* previewCore_ = nullptr;
		void* previewSound_ = nullptr;
		void* previewChannel_ = nullptr;

		[[nodiscard]] bool load();
	public:
		explicit FmodRuntime(std::filesystem::path installDirectory) : installDirectory_(std::move(installDirectory)) {}
		~FmodRuntime();

		FmodRuntime(const FmodRuntime&) = delete;
		FmodRuntime& operator=(const FmodRuntime&) = delete;

		// Loads the core banks of the game and then the two banks, and looks the event up.
		[[nodiscard]] ValidateResult validateBank(const std::filesystem::path& bankPath, const std::filesystem::path& stringsBankPath, const std::string& eventPath);

		// Plays a wav file on the default output; false with the reason in `error`.
		[[nodiscard]] bool previewWav(const std::filesystem::path& path, std::string& error);
		void stopPreview();
		[[nodiscard]] bool isPreviewPlaying();

		// Keeps the preview going; call every 50-100 ms while it plays.
		void update();
	};
}
