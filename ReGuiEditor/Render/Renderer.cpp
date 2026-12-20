#include "Renderer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

bool rend::Renderer::init(const rend::DeviceOptions& options) {
	if (!this->d3d11Device_.init(options)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to initialize D3D11Device!");
		return false;
	}

	return true;
}
