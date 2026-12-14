#pragma once
#include <MyGui/MyGUI_IVertexBuffer.h>
#include <MyGui/MyGUI_VertexData.h>

#include <Render/Common/RefCounter.hpp>
#include <Render/ResourceManager.hpp>
#include <Render/Resources/Buffers/VertexBuffer.hpp>

#include <cstddef>
#include <cstdint>

namespace gamegui {
	class MyGuiVertexBuffer : public MyGUI::IVertexBuffer {
		rend::RefCountPtr<rend::VertexBuffer> buffer_;
		size_t vertexCount_ = 0;

		rend::ResourceManager& resourceManager_;
		uint32_t id_ = 0;

		MyGUI::Vertex* mappedData_ = nullptr;

	public:
		explicit MyGuiVertexBuffer(rend::ResourceManager& resourceManager) : resourceManager_(resourceManager) {}
		~MyGuiVertexBuffer() override;

		void setVertexCount(size_t _count) override;
		size_t getVertexCount() const override { return this->vertexCount_; }

		MyGUI::Vertex* lock() override;
		void unlock() override;

		const rend::RefCountPtr<rend::VertexBuffer>& getBuffer() const { return this->buffer_; }
	};
}
