#pragma once
#include "BlurrySubSkin.hpp"
#include "BlurrySubSkinRenderer.hpp"

#include <Render/ResourceManager.hpp>
#include <Render/Resources/ShaderResourceView.hpp>

#include <MyGui/MyGUI_IObject.h>

#include <vector>

namespace gamegui {
	class BlurrySubSkinRegistry {
		rend::ResourceManager& resourceManager_;

		BlurrySubSkinRenderer& renderer_;
		std::vector<BlurrySubSkin*> instances_;

		void createSubSkin(MyGUI::IObject*& object);
	public:
		BlurrySubSkinRegistry(BlurrySubSkinRenderer& renderer, rend::ResourceManager& resourceManager) : resourceManager_(resourceManager), renderer_(renderer) {}

		void registerFactories();
		void unregisterFactories();

		[[nodiscard]] BlurrySubSkinRenderer& getRenderer() const { return this->renderer_; }
		[[nodiscard]] rend::ResourceManager& getResourceManager() const { return this->resourceManager_; }

		void addInstance(BlurrySubSkin* instance) { this->instances_.push_back(instance); }
		void removeInstance(BlurrySubSkin* instance) { std::erase(this->instances_, instance); }

		void updateAllInstances(const rend::ShaderResourceView* backdropView, int canvasWidth, int canvasHeight) {
			for (BlurrySubSkin* instance : this->instances_)
				instance->updateComposite(backdropView, canvasWidth, canvasHeight);
		}
	};
}
