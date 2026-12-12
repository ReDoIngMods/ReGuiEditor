#pragma once
#include <Base/FileSystem/IFileSystem.hpp>

#include <Windows.h>
#include <d3dcommon.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace rend {
	class ShaderIncludeHandler final : public ID3DInclude {
		base::IFileSystem& fileSystem_;

		std::filesystem::path baseDirectory_;
		std::vector<std::string> includedFiles_;
		std::unordered_map<const void*, std::vector<uint8_t>> openBuffers_;
	public:
		ShaderIncludeHandler(base::IFileSystem& fileSystem, std::filesystem::path baseDirectory) : fileSystem_(fileSystem), baseDirectory_(std::move(baseDirectory)) {}

		[[nodiscard]] const std::vector<std::string>& getIncludedFiles() const { return this->includedFiles_; }

		HRESULT Open(D3D_INCLUDE_TYPE includeType, LPCSTR fileName, LPCVOID parentData, LPCVOID* outputData, UINT* outputSize) override;
		HRESULT Close(LPCVOID data) override;
	};
}
