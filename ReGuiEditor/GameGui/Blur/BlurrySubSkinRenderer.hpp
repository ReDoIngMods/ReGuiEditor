#pragma once
#include <Render/FullscreenPass.hpp>
#include <Render/ResourceManager.hpp>
#include <Render/Resources/RenderView.hpp>
#include <Render/Resources/SamplerState.hpp>
#include <Render/Resources/ShaderResourceView.hpp>

#include <MyGui/MyGUI_Types.h>

namespace gamegui {
	class BlurrySubSkinRenderer {
		struct ConstantBufferData {
			float backdropUV[4]{};
			float atlasUV[4]{};
		};

		rend::ResourceManager& resourceManager_;

		rend::FullscreenPass fullscreenPass_;

		rend::SamplerStateHandle samplerState_;
	public:
		explicit BlurrySubSkinRenderer(rend::ResourceManager& resourceManager) : resourceManager_(resourceManager) {}

		bool initialize();
		void cleanup();

		void composite(const rend::ShaderResourceView* backdropView, const MyGUI::FloatRect& backdropUV, const rend::ShaderResourceView* atlasView, const MyGUI::FloatRect& atlasUV, rend::RenderView* destinationView, int destinationWidth, int destinationHeight);
	};
}
