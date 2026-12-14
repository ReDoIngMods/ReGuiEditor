#include "MyGuiVertexBuffer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Render/ResourceManager.hpp>
#include <Render/Resources/Buffers/BufferResource.hpp>

#include <MyGui/MyGUI_VertexData.h>

#include "SceneChanges.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

gamegui::MyGuiVertexBuffer::~MyGuiVertexBuffer() {
	this->unlock();
	SceneChanges::mark();
}

void gamegui::MyGuiVertexBuffer::setVertexCount(size_t _count) {
	if (_count == this->vertexCount_ && this->buffer_)
		return;

	this->unlock();
	SceneChanges::mark();
	this->buffer_.reset();
	this->vertexCount_ = 0;

	if (_count == 0)
		return;

	this->buffer_ = this->resourceManager_.createVertexBuffer(sizeof(MyGUI::Vertex), static_cast<uint32_t>(_count));
	if (!this->buffer_) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiVertexBuffer::setVertexCount: Failed to create vertex buffer for {} vertices.", _count);
		return;
	}

	static std::atomic<uint32_t> nextBufferId = 0;
	if (this->id_ == 0)
		this->id_ = ++nextBufferId;

	this->buffer_->setDebugName("MyGUI::VertexBuffer #{}", this->id_);

	this->vertexCount_ = _count;
}

MyGUI::Vertex* gamegui::MyGuiVertexBuffer::lock() {
	if (!this->buffer_)
		return nullptr;

	if (this->mappedData_)
		return this->mappedData_;

	if (!this->buffer_->mapBuffer(&this->mappedData_, rend::BufferMapType::WriteDiscard)) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiVertexBuffer::lock: Failed to map vertex buffer.");
		this->mappedData_ = nullptr;
	}

	return this->mappedData_;
}

void gamegui::MyGuiVertexBuffer::unlock() {
	if (!this->mappedData_)
		return;

	if (!this->buffer_->unmapBuffer())
		LOG_ERROR(CATEGORY_GUI, "MyGuiVertexBuffer::unlock: Failed to unmap vertex buffer.");

	this->mappedData_ = nullptr;
	SceneChanges::mark();
}
