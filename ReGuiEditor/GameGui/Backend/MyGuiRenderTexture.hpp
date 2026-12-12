#pragma once
#include <MyGui/MyGUI_IRenderTarget.h>
#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_IVertexBuffer.h>
#include <MyGui/MyGUI_RenderTargetInfo.h>

#include <Render/Common/RefCounter.hpp>

#include <Render/Resources/PipelineContext.hpp>
#include <Render/Resources/RenderView.hpp>

#include <cstddef>

namespace gamegui {
	class MyGuiRenderManager;
	class MyGuiTexture;

	class MyGuiRenderTexture : public MyGUI::IRenderTarget {
		MyGuiTexture* texture_ = nullptr;
		MyGuiRenderManager& renderManager_;

		rend::RefCountPtr<rend::PipelineContext> pipelineContext_;
		rend::RefCountPtr<rend::RenderView> renderView_;

		MyGUI::RenderTargetInfo renderTargetInfo_{};
		bool isActive_ = false;
	public:
		MyGuiRenderTexture(MyGuiTexture* texture, MyGuiRenderManager& renderManager);

		void begin() override;
		void end() override;

		void doRender(MyGUI::IVertexBuffer* _buffer, MyGUI::ITexture* _texture, size_t _count) override;

		const MyGUI::RenderTargetInfo& getInfo() const override {
			return this->renderTargetInfo_;
		}
	};
}
