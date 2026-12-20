#pragma once
#include "D3D11Device.hpp"
#include <Base/FileSystem/IFileSystem.hpp>
#include "ResourceManager.hpp"
#include "ShaderManager.hpp"

#include <Base/Cache/ICache.hpp>

namespace rend {
	class Renderer {
		base::IFileSystem& fileSystem_;

		rend::D3D11Device d3d11Device_;
		rend::ResourceManager resourceManager_;
		rend::ShaderManager shaderManager_;
	public:
		Renderer(base::IFileSystem& fileSystem, base::ICache& cache) : fileSystem_(fileSystem), resourceManager_(*this), shaderManager_(fileSystem, cache) {}

		Renderer(const Renderer&) = delete;
		Renderer& operator=(const Renderer&) = delete;

		[[nodiscard]] bool init(const rend::DeviceOptions& options = {});

		base::IFileSystem& getFileSystem() { return this->fileSystem_; }
		rend::D3D11Device& getD3D11Device() { return this->d3d11Device_; }
		rend::ResourceManager& getResourceManager() { return this->resourceManager_; }
		rend::ShaderManager& getShaderManager() { return this->shaderManager_; }
	};
}
