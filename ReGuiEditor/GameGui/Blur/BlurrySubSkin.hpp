#pragma once
#include "BlurSkinTexture.hpp"

#include "../Backend/MyGuiTexture.hpp"

#include <MyGui/MyGUI_ILayerNode.h>
#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_RTTI.h>
#include <MyGui/MyGUI_SubSkin.h>

#include <Render/Resources/ShaderResourceView.hpp>

namespace gamegui {
	class BlurrySubSkinRegistry;

	class BlurrySubSkin : public MyGUI::SubSkin {
		MYGUI_RTTI_DERIVED(BlurrySubSkin)

		BlurrySubSkinRegistry& registry_;
		BlurSkinTexture compositeTexture_;
		MyGuiTexture* atlasTexture_ = nullptr;

		int compositeWidth_ = 1;
		int compositeHeight_ = 1;

		bool ensureCompositeTarget(int width, int height);
	public:
		explicit BlurrySubSkin(BlurrySubSkinRegistry& registry);
		~BlurrySubSkin() override = default;

		void createDrawItem(MyGUI::ITexture* _texture, MyGUI::ILayerNode* _node) override;
		void destroyDrawItem() override;

		void doRender() override;

		void updateComposite(const rend::ShaderResourceView* backdropView, int canvasWidth, int canvasHeight);
	};
}
