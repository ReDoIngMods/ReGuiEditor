#include "IndexBuffer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Windows.h>
#include <d3d11.h>

#include <cstdint>
#include <vector>

bool rend::IndexBuffer::init(rend::IndexBufferFormat format, uint32_t indexCount, const void* initialData, bool allowRead, bool allowWrite) {
	if (indexCount == 0)
		indexCount = 1;

	uint32_t strideSize = rend::getIndexBufferFormatSize(format);
	if (strideSize == 0) {
		LOG_ERROR(CATEGORY_RENDER, "Invalid index buffer format");
		return false;
	}

	this->allowReadAccess_ = allowRead;
	this->allowWriteAccess_ = allowWrite;

	if (!this->createBuffer(D3D11_BIND_INDEX_BUFFER, strideSize * indexCount, initialData, "Failed to create index buffer"))
		return false;

	this->indexCount_ = indexCount;
	this->format_ = format;
	return true;
}

bool rend::IndexBuffer::resizeBuffer(uint32_t newCount, bool copyOldData, bool forceShrink) {
	if (newCount == 0)
		newCount = 1;

	if (!forceShrink && newCount <= this->indexCount_)
		return true;

	std::vector<BYTE> oldData;
	if (copyOldData && this->buffer_) {
		oldData.resize(this->bufferSize_);

		if (!this->readRawBuffer(oldData.data(), this->bufferSize_)) {
			LOG_ERROR(CATEGORY_RENDER, "Failed to read old data from index buffer for resizing");
			return false;
		}
	}

	uint32_t strideSize = rend::getIndexBufferFormatSize(this->format_);
	if (strideSize == 0) {
		LOG_ERROR(CATEGORY_RENDER, "Invalid index buffer format during resize");
		return false;
	}

	const uint32_t byteWidth = strideSize * newCount;
	if (copyOldData)
		oldData.resize(byteWidth);

	this->buffer_.reset();

	if (!this->createBuffer(D3D11_BIND_INDEX_BUFFER, byteWidth, oldData.empty() ? nullptr : oldData.data(), "Failed to create index buffer"))
		return false;

	this->indexCount_ = newCount;
	return true;
}

bool rend::IndexBuffer::changeFormat(rend::IndexBufferFormat newFormat, bool copyOldData) {
	if (newFormat == this->format_) {
		LOG_WARNING(CATEGORY_RENDER, "New format is the same as the current format. No changes made.");
		return true;
	}

	uint32_t newStrideSize = rend::getIndexBufferFormatSize(newFormat);
	if (newStrideSize == 0) {
		LOG_ERROR(CATEGORY_RENDER, "Invalid new index buffer format");
		return false;
	}

	std::vector<BYTE> updatedData;
	if (copyOldData && this->buffer_) {
		std::vector<BYTE> oldData(this->bufferSize_);

		if (!this->readRawBuffer(oldData.data(), this->bufferSize_)) {
			LOG_ERROR(CATEGORY_RENDER, "Failed to read old data from index buffer for format change");
			return false;
		}

		updatedData.resize(static_cast<size_t>(newStrideSize) * this->indexCount_);

		switch (newFormat) {
		case rend::IndexBufferFormat::UInt16:
			for (uint32_t index = 0; index < this->indexCount_; ++index) {
				uint32_t value = reinterpret_cast<uint32_t*>(oldData.data())[index];
				reinterpret_cast<uint16_t*>(updatedData.data())[index] = static_cast<uint16_t>(value);
			}

			break;
		case rend::IndexBufferFormat::UInt32:
			for (uint32_t index = 0; index < this->indexCount_; ++index) {
				uint16_t value = reinterpret_cast<uint16_t*>(oldData.data())[index];
				reinterpret_cast<uint32_t*>(updatedData.data())[index] = static_cast<uint32_t>(value);
			}

			break;
		default:
			LOG_ERROR(CATEGORY_RENDER, "Unsupported index buffer format change");
			return false;
		}
	}

	this->buffer_.reset();

	if (!this->createBuffer(D3D11_BIND_INDEX_BUFFER, newStrideSize * this->indexCount_, updatedData.empty() ? nullptr : updatedData.data(), "Failed to recreate index buffer for format change"))
		return false;

	this->format_ = newFormat;
	return true;
}
