#pragma once
#include "../Backend/MyGuiTexture.hpp"

#include <Render/FullscreenPass.hpp>
#include <Render/ResourceManager.hpp>

#include <Render/Resources/RenderView.hpp>
#include <Render/Resources/SamplerState.hpp>

#include <string>

namespace gamegui {
	class BackgroundImageHelper {
		struct alignas(16) ConstantBufferData {
			float screenResolution[2];
			float imageResolution[2];
		};

		rend::ResourceManager& resourceManager_;
		rend::FullscreenPass fullscreenPass_;
		rend::SamplerStateHandle samplerState_;

		MyGuiTexture* backgroundTexture_ = nullptr;
	public:
		explicit BackgroundImageHelper(rend::ResourceManager& resourceManager) : resourceManager_(resourceManager) {}
		~BackgroundImageHelper() { this->cleanup(); }

		bool initialize();
		void cleanup();

		void setBackgroundTexture(const std::string& path);

		void render(rend::RenderView* renderView, float width, float height);
	};
}
