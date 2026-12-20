#pragma once
#include "../Backend/MyGuiTexture.hpp"
#include "BackgroundVideo.hpp"

#include <Render/FullscreenPass.hpp>
#include <Render/ResourceManager.hpp>

#include <Render/Resources/RenderView.hpp>
#include <Render/Resources/SamplerState.hpp>
#include <Render/Resources/Texture2D.hpp>

#include <memory>
#include <string>

namespace base {
	class IFileSystem;
}

namespace gamegui {
	enum class BackgroundMode {
		Game,  // The picture of the game's loading screen.
		Image, // A picture file chosen by the user.
		Video, // A video file chosen by the user, looped.
		Color  // Only the colour.
	};

	enum class BackgroundFit {
		Contain, // The whole picture; bars of the colour fill the rest.
		Cover,   // Fills the canvas; the edges of the picture are cut off.
		Stretch  // Fills the canvas; the picture is distorted.
	};

	struct BackgroundSettings {
		BackgroundMode mode = BackgroundMode::Game;
		std::string imagePath;
		std::string videoPath;
		BackgroundFit fit = BackgroundFit::Contain;
		float dim = 0.0f; // 0 to 1: how far the picture is darkened
		float color[3] = { 0.0f, 0.0f, 0.0f };
		int videoMaxHeight = 1080;
	};

	class BackgroundImageHelper {
		struct alignas(16) ConstantBufferData {
			float screenResolution[2];
			float imageResolution[2];
			float fit;
			float dim;
			float hasImage;
			float padding;
			float barColor[4];
		};

		rend::ResourceManager& resourceManager_;
		base::IFileSystem& fileSystem_;
		rend::FullscreenPass fullscreenPass_;
		rend::SamplerStateHandle samplerState_;

		// The picture of the game, loaded through MyGUI.
		MyGuiTexture* gameTexture_ = nullptr;
		// The picture of a file or the pictures of a video.
		rend::Texture2DHandle customTexture_;
		// Stands in when there is no picture, so the shader always has something to read.
		rend::Texture2DHandle blankTexture_;

		std::unique_ptr<BackgroundVideo> video_;

		BackgroundSettings settings_;
		bool hasSettings_ = false;
		bool suspended_ = false;

		void setGameTexture(const std::string& path);
		void clearSources();
		[[nodiscard]] bool loadImage(const std::string& path);
		[[nodiscard]] bool loadVideo(const std::string& path, int maxHeight);
	public:
		BackgroundImageHelper(rend::ResourceManager& resourceManager, base::IFileSystem& fileSystem) : resourceManager_(resourceManager), fileSystem_(fileSystem) {}
		~BackgroundImageHelper() { this->cleanup(); }

		bool initialize();
		void cleanup();

		// Changes what is drawn. Only what actually differs is reloaded, so it is cheap to call with the same settings.
		void apply(const BackgroundSettings& settings);

		// A suspended video stands still, for a window that is not in front.
		void setSuspended(bool suspended);

		// Whether a video in the background has a new picture that the next draw will show.
		[[nodiscard]] bool hasNewFrame() const { return this->video_ && this->video_->hasNewFrame(); }

		void render(rend::RenderView* renderView, float width, float height);
	};
}
