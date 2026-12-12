#include "VertexBuffer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <d3d11.h>

#include <cstdint>
#include <vector>

bool rend::VertexBuffer::init(uint32_t vertexSize, uint32_t vertexCount, const void* initialData, bool allowRead, bool allowWrite) {
	if (vertexSize == 0) {
		LOG_ERROR(CATEGORY_RENDER, "Vertex size must be greater than zero");
		return false;
	}

	if (vertexCount == 0)
		vertexCount = 1;

	this->allowReadAccess_ = allowRead;
	this->allowWriteAccess_ = allowWrite;

	if (!this->createBuffer(D3D11_BIND_VERTEX_BUFFER, vertexSize * vertexCount, initialData, "Failed to create vertex buffer"))
		return false;

	this->vertexSize_ = vertexSize;
	this->elementCount_ = vertexCount;
	return true;
}

bool rend::VertexBuffer::resizeBuffer(uint32_t newCount, bool copyOldData) {
	if (newCount == 0) {
		LOG_ERROR(CATEGORY_RENDER, "New count must be greater than zero");
		return false;
	}

	if (newCount == this->elementCount_)
		return true;

	std::vector<uint8_t> oldData;
	if (copyOldData) {
		oldData.resize(this->bufferSize_);

		if (!this->readRawBuffer(oldData.data(), this->bufferSize_)) {
			LOG_ERROR(CATEGORY_RENDER, "Failed to read old buffer data for resizing");
			return false;
		}
	}

	const uint32_t byteWidth = this->vertexSize_ * newCount;
	if (copyOldData)
		oldData.resize(byteWidth);

	this->buffer_.reset();

	if (!this->createBuffer(D3D11_BIND_VERTEX_BUFFER, byteWidth, oldData.empty() ? nullptr : oldData.data(), "Failed to resize vertex buffer"))
		return false;

	this->elementCount_ = newCount;
	return true;
}
