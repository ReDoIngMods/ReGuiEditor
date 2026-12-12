#include "ConstantBuffer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "../../Common/Alignment.hpp"

#include <d3d11.h>

#include <cstdint>
#include <cstring>
#include <vector>

bool rend::ConstantBuffer::init(uint32_t dataSize, const void* initialData) {
	if (dataSize == 0) {
		LOG_ERROR(CATEGORY_RENDER, "Data size must be greater than zero");
		return false;
	}

	const uint32_t alignedSize = rend::alignTo(dataSize, 16u);

	std::vector<uint8_t> paddedData;
	if (initialData) {
		paddedData.assign(alignedSize, 0);
		memcpy(paddedData.data(), initialData, dataSize);
	}

	this->allowWriteAccess_ = true;

	return this->createBuffer(D3D11_BIND_CONSTANT_BUFFER, alignedSize, initialData ? paddedData.data() : nullptr, "Failed to create constant buffer");
}
