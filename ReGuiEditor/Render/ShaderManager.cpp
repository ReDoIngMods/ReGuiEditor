#include "ShaderManager.hpp"

#include "ShaderIncludeHandler.hpp"
#include "Resources/Shaders/ShaderBlob.hpp"
#include "Resources/Shaders/ShaderResource.hpp"

#include "Common/RefCounter.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Base/Math/Hash.hpp>

#include <Windows.h>
#include <d3dcommon.h>
#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler.lib")

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <vector>

const rend::ShaderManager::StageInfo& rend::ShaderManager::getStageInfo(rend::ShaderType shaderType) {
	static constexpr StageInfo vertex = { "VERTEX_SHADER", "vs_5_0", "vs" };
	static constexpr StageInfo pixel = { "PIXEL_SHADER", "ps_5_0", "ps" };
	static constexpr StageInfo compute = { "COMPUTE_SHADER", "cs_5_0", "cs" };

	switch (shaderType) {
	case rend::ShaderType::Vertex: return vertex;
	case rend::ShaderType::Compute: return compute;
	default: return pixel;
	}
}

struct rend::ShaderManager::Request {
	const std::string& shaderPath;
	const std::string& entrypoint;
	const std::vector<std::string>& macros;

	rend::ShaderType shaderType;
	uint64_t hash;

	[[nodiscard]] base::CacheKey cacheKey() const {
		const std::string name = std::filesystem::path(this->shaderPath).stem().string();
		return { "Shaders", std::format("{}_{}_{:016x}", rend::ShaderManager::getStageInfo(this->shaderType).cachePrefix, name, this->hash), SHADER_CACHE_VERSION };
	}
};

uint64_t rend::ShaderManager::computeRequestHash(const std::string& shaderPath, const std::string& entrypoint, const std::vector<std::string>& macros, rend::ShaderType shaderType) {
	size_t hash = 0;
	base::hashCombine(hash, shaderPath);
	base::hashCombine(hash, entrypoint);
	for (const std::string& macro : macros)
		base::hashCombine(hash, macro);

	base::hashCombine(hash, static_cast<uint64_t>(shaderType));
	return hash;
}

rend::ShaderBlobHandle rend::ShaderManager::makeShaderBlob(const void* bytecode, size_t size, uint64_t hash) {
	ID3DBlob* blob = nullptr;
	if (FAILED(D3DCreateBlob(size, &blob)) || !blob)
		return nullptr;

	std::memcpy(blob->GetBufferPointer(), bytecode, size);

	rend::RefCountPtr<ID3DBlob> blobHandle = rend::makeRefCountPtr(blob);
	return rend::makeRefCountPtr(new rend::ShaderBlob(blobHandle, hash));
}

rend::ShaderBlobHandle rend::ShaderManager::loadFromCache(const Request& request) {
	CacheEntry entry;
	if (!this->cache_.load(request.cacheKey(), entry) || entry.bytecode.empty())
		return nullptr;

	return makeShaderBlob(entry.bytecode.data(), entry.bytecode.size(), request.hash);
}

void rend::ShaderManager::storeToCache(const Request& request, ID3DBlob* blob, const std::vector<std::string>& includes) {
	const size_t blobSize = blob->GetBufferSize();
	if (blobSize == 0) {
		LOG_ERROR(CATEGORY_RENDER, "Compiled shader '{}' has an invalid size.", request.shaderPath);
		return;
	}

	CacheEntry entry;
	const auto* bytes = static_cast<const uint8_t*>(blob->GetBufferPointer());
	entry.bytecode.assign(bytes, bytes + blobSize);

	std::vector<std::filesystem::path> dependencies{ request.shaderPath };
	dependencies.insert(dependencies.end(), includes.begin(), includes.end());

	(void)this->cache_.store(request.cacheKey(), dependencies, entry);
}

rend::ShaderBlobHandle rend::ShaderManager::compile(const Request& request, std::vector<std::string>& outputIncludes) {
	const StageInfo& stage = rend::ShaderManager::getStageInfo(request.shaderType);

	std::vector<uint8_t> source;
	if (!this->fileSystem_.readFile(request.shaderPath, source)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to read shader file '{}'.", request.shaderPath);
		return nullptr;
	}

	constexpr std::string_view utf8Bom = "\xEF\xBB\xBF";
	size_t sourceOffset = 0;
	if (source.size() >= utf8Bom.size() && std::memcmp(source.data(), utf8Bom.data(), utf8Bom.size()) == 0)
		sourceOffset = utf8Bom.size();

	std::vector<D3D_SHADER_MACRO> d3dMacros;
	d3dMacros.reserve(request.macros.size() + 2);
	d3dMacros.push_back({ stage.define, "1" });
	for (const std::string& macro : request.macros)
		d3dMacros.push_back({ macro.c_str(), "1" });

	d3dMacros.push_back({ nullptr, nullptr });

	rend::ShaderIncludeHandler includeHandler(this->fileSystem_, std::filesystem::path(request.shaderPath).parent_path());

	rend::RefCountPtr<ID3DBlob> bytecode;
	rend::RefCountPtr<ID3DBlob> errors;
	const HRESULT result = D3DCompile(source.data() + sourceOffset, source.size() - sourceOffset, request.shaderPath.c_str(), d3dMacros.data(), &includeHandler, request.entrypoint.c_str(), stage.targetProfile, 0, 0, bytecode.releaseAndGetAddressOf(), errors.releaseAndGetAddressOf());

	const char* diagnostics = errors ? static_cast<const char*>(errors->GetBufferPointer()) : "";
	if (FAILED(result) || !bytecode) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to compile shader '{}'\n{}", request.shaderPath, diagnostics);
		return nullptr;
	}

	if (errors)
		LOG_WARNING(CATEGORY_RENDER, "Shader '{}' compiled with warnings\n{}", request.shaderPath, diagnostics);

	outputIncludes = includeHandler.getIncludedFiles();
	return rend::makeRefCountPtr(new rend::ShaderBlob(bytecode, request.hash));
}

rend::ShaderBlobHandle rend::ShaderManager::loadBlob(const std::string& shaderPath, const std::string& entrypoint, const std::vector<std::string>& macros, rend::ShaderType shaderType) {
	const Request request{ shaderPath, entrypoint, macros, shaderType, computeRequestHash(shaderPath, entrypoint, macros, shaderType) };

	if (rend::ShaderBlobHandle cached = this->loadFromCache(request))
		return cached;

	LOG_INFO(CATEGORY_RENDER, "Shader cache miss: '{}' entrypoint '{}' hash {:016x}", shaderPath, entrypoint, request.hash);

	std::vector<std::string> includes;
	rend::ShaderBlobHandle compiled = this->compile(request, includes);
	if (compiled)
		this->storeToCache(request, compiled->getBlob(), includes);

	return compiled;
}
