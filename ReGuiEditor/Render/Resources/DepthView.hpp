#pragma once
#include "Resource.hpp"
#include "Texture2D.hpp"

#include "../Common/RefCounter.hpp"

#include <d3d11.h>

namespace rend {
	// A texture that depth is written to and tested against while drawing. The texture must have been made with `Texture2DFlags::DepthStencil`.
	class DepthView : public rend::RefCounter<rend::Resource> {
		rend::Texture2DHandle texture_;
		rend::RefCountPtr<ID3D11DepthStencilView> depthStencilView_ = nullptr;
	public:
		[[nodiscard]] bool init(rend::Texture2D* texture);

		[[nodiscard]] rend::Texture2DHandle getTexture() const { return this->texture_; }
		[[nodiscard]] rend::RefCountPtr<ID3D11DepthStencilView> getDepthStencilView() const { return this->depthStencilView_; }
	};

	typedef rend::RefCountPtr<rend::DepthView> DepthViewHandle;
}
