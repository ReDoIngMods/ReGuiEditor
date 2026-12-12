#pragma once
#include "../Backend/MyGuiTexture.hpp"

#include <Render/ResourceManager.hpp>
#include <Render/Resources/RenderView.hpp>

#include <string>

namespace gamegui {
	class BlurSkinTexture {
		rend::ResourceManager& resourceManager_;

		MyGuiTexture* texture_ = nullptr;
		rend::RenderViewHandle renderView_;

		std::string name_;
	public:
		explicit BlurSkinTexture(rend::ResourceManager& resourceManager) : resourceManager_(resourceManager) {}
		~BlurSkinTexture() { this->cleanup(); }

		BlurSkinTexture(const BlurSkinTexture&) = delete;
		BlurSkinTexture& operator=(const BlurSkinTexture&) = delete;

		bool initialize(const std::string& name, int width, int height);
		void cleanup();

		bool resize(int width, int height);

		const std::string& getName() const { return this->name_; }
		rend::RenderView* getRenderView() const { return this->renderView_.get(); }
	};
}
