#include "ShaderIncludeHandler.hpp"

#include <algorithm>
#include <utility>

HRESULT rend::ShaderIncludeHandler::Open(D3D_INCLUDE_TYPE, LPCSTR fileName, LPCVOID, LPCVOID* outputData, UINT* outputSize) {
	const std::string path = (this->baseDirectory_ / fileName).string();

	std::vector<uint8_t> content;
	if (!this->fileSystem_.readFile(path, content))
		return E_FAIL;

	if (std::find(this->includedFiles_.begin(), this->includedFiles_.end(), path) == this->includedFiles_.end())
		this->includedFiles_.push_back(path);

	auto [stored, _] = this->openBuffers_.insert_or_assign(content.data(), std::move(content));
	*outputData = stored->second.data();
	*outputSize = static_cast<UINT>(stored->second.size());
	return S_OK;
}

HRESULT rend::ShaderIncludeHandler::Close(LPCVOID data) {
	this->openBuffers_.erase(data);
	return S_OK;
}
