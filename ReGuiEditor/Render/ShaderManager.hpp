#pragma once
#include <Base/FileSystem/IFileSystem.hpp>

#include <Base/Cache/CacheArchive.hpp>
#include <Base/Cache/CacheSerializable.hpp>
#include <Base/Cache/ICache.hpp>

#include "Resources/Shaders/ShaderBlob.hpp"
#include "Resources/Shaders/ShaderResource.hpp"

#include <d3dcommon.h>

#include <cstdint>
#include <string>
#include <vector>

namespace rend {
	class ShaderManager {
		static constexpr uint32_t SHADER_CACHE_VERSION = 7;

		struct Request;

		struct CacheEntry final : base::CacheSerializable {
			std::vector<uint8_t> bytecode;

			void bind(base::CacheArchive& archive) override {
				archive.field(this->bytecode);
			}
		};

		struct StageInfo {
			const char* define;
			const char* targetProfile;
			const char* cachePrefix;
		};

		base::IFileSystem& fileSystem_;
		base::ICache& cache_;

		[[nodiscard]] static const StageInfo& getStageInfo(rend::ShaderType shaderType);
		[[nodiscard]] static uint64_t computeRequestHash(const std::string& shaderPath, const std::string& entrypoint, const std::vector<std::string>& macros, rend::ShaderType shaderType);
		[[nodiscard]] static rend::ShaderBlobHandle makeShaderBlob(const void* bytecode, size_t size, uint64_t hash);

		[[nodiscard]] rend::ShaderBlobHandle loadFromCache(const Request& request);
		void storeToCache(const Request& request, ID3DBlob* blob, const std::vector<std::string>& includes);
		[[nodiscard]] rend::ShaderBlobHandle compile(const Request& request, std::vector<std::string>& outputIncludes);
	public:
		ShaderManager(base::IFileSystem& fileSystem, base::ICache& cache) : fileSystem_(fileSystem), cache_(cache) {}

		[[nodiscard]] rend::ShaderBlobHandle loadBlob(const std::string& shaderPath, const std::string& entrypoint, const std::vector<std::string>& macros, rend::ShaderType shaderType);
	};
}
