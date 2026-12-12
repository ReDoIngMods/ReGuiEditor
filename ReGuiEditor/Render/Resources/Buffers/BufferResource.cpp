#include "BufferResource.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "../../Common/RefCounter.hpp"

#include "../../Renderer.hpp"

#include <Windows.h>
#include <d3d11.h>

#include <cstdint>
#include <cstring>
#include <d3d11_1.h>

rend::BufferResource::~BufferResource() {
	if (this->isMapped_) {
		LOG_WARNING(CATEGORY_RENDER, "Buffer is still mapped! You fucked something up mate... fix yo shit dumbass");

		this->getRenderer().getD3D11Device().getDeviceContext1()->Unmap(this->buffer_, 0);
	}
}

bool rend::BufferResource::createBuffer(UINT bindFlags, uint32_t byteWidth, const void* initialData, const char* failureMessage) {
	D3D11_BUFFER_DESC bufferDesc;
	ZeroMemory(&bufferDesc, sizeof(D3D11_BUFFER_DESC));
	bufferDesc.ByteWidth = byteWidth;

	if (this->allowReadAccess_) {
		bufferDesc.Usage = D3D11_USAGE_STAGING;
		bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ | (this->allowWriteAccess_ ? D3D11_CPU_ACCESS_WRITE : 0);
	} else {
		bufferDesc.Usage = this->allowWriteAccess_ ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
		bufferDesc.CPUAccessFlags = this->allowWriteAccess_ ? D3D11_CPU_ACCESS_WRITE : 0;
		bufferDesc.BindFlags = bindFlags;
	}

	D3D11_SUBRESOURCE_DATA initData;
	ZeroMemory(&initData, sizeof(D3D11_SUBRESOURCE_DATA));
	initData.pSysMem = initialData;

	rend::RefCountPtr<ID3D11Device1> device = this->getRenderer().getD3D11Device().getDevice1();
	HRESULT result = device->CreateBuffer(&bufferDesc, initialData ? &initData : nullptr, this->buffer_.releaseAndGetAddressOf());
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "{}! HRESULT: 0x{:08X}", failureMessage, static_cast<uint32_t>(result));
		return false;
	}

	this->bufferSize_ = byteWidth;
	return true;
}

uint32_t rend::BufferResource::getBufferSize() const {
	return this->bufferSize_;
}

bool rend::BufferResource::mapBuffer(void** data, rend::BufferMapType mapType) {
	if (!this->buffer_) {
		LOG_ERROR(CATEGORY_RENDER, "Cannot map an uninitialised buffer");
		return false;
	}

	if (!data) {
		LOG_ERROR(CATEGORY_RENDER, "Data pointer is null");
		return false;
	}

	if (this->isMapped_) {
		LOG_ERROR(CATEGORY_RENDER, "Buffer is already mapped");
		return false;
	}

	D3D11_MAP d3dMapType;
	switch (mapType) {
	case rend::BufferMapType::Read:
		d3dMapType = D3D11_MAP_READ;

		if (!this->allowReadAccess_) {
			LOG_ERROR(CATEGORY_RENDER, "Buffer was not created with read access");
			return false;
		}

		break;
	case rend::BufferMapType::Write:
		d3dMapType = D3D11_MAP_WRITE;

		if (!this->allowWriteAccess_) {
			LOG_ERROR(CATEGORY_RENDER, "Buffer was not created with write access");
			return false;
		}

		break;
	case rend::BufferMapType::ReadWrite:
		d3dMapType = D3D11_MAP_READ_WRITE;

		if (!this->allowReadAccess_ || !this->allowWriteAccess_) {
			LOG_ERROR(CATEGORY_RENDER, "Buffer was not created with read/write access");
			return false;
		}

		break;
	case rend::BufferMapType::WriteDiscard:
		d3dMapType = D3D11_MAP_WRITE_DISCARD;

		if (!this->allowWriteAccess_) {
			LOG_ERROR(CATEGORY_RENDER, "Buffer was not created with write access");
			return false;
		}

		break;
	case rend::BufferMapType::WriteNoOverwrite:
		d3dMapType = D3D11_MAP_WRITE_NO_OVERWRITE;

		if (!this->allowWriteAccess_) {
			LOG_ERROR(CATEGORY_RENDER, "Buffer was not created with write access");
			return false;
		}

		break;
	default:
		LOG_ERROR(CATEGORY_RENDER, "Invalid BufferMapType specified");
		return false;
	}

	D3D11_MAPPED_SUBRESOURCE mappedResource;
	HRESULT result = this->getRenderer().getD3D11Device().getDeviceContext1()->Map(this->buffer_, 0, d3dMapType, 0, &mappedResource);
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to map buffer resource! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
		return false;
	}

	this->isMapped_ = true;

	*data = mappedResource.pData;
	return true;
}

bool rend::BufferResource::unmapBuffer() {
	if (!this->buffer_) {
		LOG_ERROR(CATEGORY_RENDER, "Cannot unmap an uninitialised buffer");
		return false;
	}

	if (!this->isMapped_) {
		LOG_ERROR(CATEGORY_RENDER, "Buffer is not mapped");
		return false;
	}

	this->getRenderer().getD3D11Device().getDeviceContext1()->Unmap(this->buffer_, 0);

	this->isMapped_ = false;
	return true;
}

bool rend::BufferResource::readRawBuffer(void* destination, uint32_t size) {
	if (!this->buffer_) {
		LOG_ERROR(CATEGORY_RENDER, "Cannot read from an uninitialised buffer");
		return false;
	}

	if (!destination) {
		LOG_ERROR(CATEGORY_RENDER, "Destination pointer is null");
		return false;
	}

	if (size > this->getBufferSize()) {
		LOG_ERROR(CATEGORY_RENDER, "Read size exceeds buffer size");
		return false;
	}

	void* data = nullptr;
	if (!this->mapBuffer(&data, rend::BufferMapType::Read)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to map buffer for reading");
		return false;
	}

	memcpy(destination, data, size);

	if (!this->unmapBuffer()) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to unmap buffer after reading");
		return false;
	}

	return true;
}

bool rend::BufferResource::writeRawBuffer(const void* source, uint32_t size) {
	if (!this->buffer_) {
		LOG_ERROR(CATEGORY_RENDER, "Cannot write to an uninitialised buffer");
		return false;
	}

	if (!source) {
		LOG_ERROR(CATEGORY_RENDER, "Source pointer is null");
		return false;
	}

	if (size > this->getBufferSize()) {
		LOG_ERROR(CATEGORY_RENDER, "Write size exceeds buffer size");
		return false;
	}

	void* data = nullptr;
	if (!this->mapBuffer(&data, rend::BufferMapType::WriteDiscard)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to map buffer for writing");
		return false;
	}

	memcpy(data, source, size);

	if (!this->unmapBuffer()) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to unmap buffer after writing");
		return false;
	}

	return true;
}