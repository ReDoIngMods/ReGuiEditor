#pragma once
#include "../../Common/Format.hpp"
#include "../../Common/RefCounter.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "../../Resources/Resource.hpp"

#include "VertexShader.hpp"

#include <d3d11.h>

#include <cstdint>
#include <cstring>
#include <vector>

constexpr uint32_t REND_APPEND_ALIGNED_ELEMENT = 0xFFFFFFFF;

namespace rend {
	struct InputLayoutDesc {
	public:
		std::vector<D3D11_INPUT_ELEMENT_DESC> inputElementDescs;

		void addElement(const char* semanticName, uint32_t semanticIndex, rend::Format format, uint32_t inputSlot = 0, uint32_t alignedByteOffset = REND_APPEND_ALIGNED_ELEMENT, bool isInstanced = false, uint32_t instanceDataStepRate = 0) {
			const rend::FormatInfo& formatInfo = rend::getFormatInfo(format);
			if (!formatInfo.isValid()) {
				LOG_ERROR(CATEGORY_RENDER, "Cannot add input layout element with invalid format: {}", formatInfo.name);
				return;
			}

			if (formatInfo.type == rend::FormatType::Typeless) {
				LOG_ERROR(CATEGORY_RENDER, "Cannot add input layout element with typeless format: {}", formatInfo.name);
				return;
			}

			if (!formatInfo.isTextureCompatible()) {
				LOG_ERROR(CATEGORY_RENDER, "Cannot add input layout element with non-texture-compatible format: {}", formatInfo.name);
				return;
			}

			D3D11_INPUT_ELEMENT_DESC d3dElementDesc;
			memset(&d3dElementDesc, 0, sizeof(D3D11_INPUT_ELEMENT_DESC));
			d3dElementDesc.SemanticName = semanticName;
			d3dElementDesc.SemanticIndex = semanticIndex;
			d3dElementDesc.Format = formatInfo.dxgiFormat;
			d3dElementDesc.InputSlot = inputSlot;
			d3dElementDesc.AlignedByteOffset = alignedByteOffset;
			d3dElementDesc.InputSlotClass = isInstanced ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA;
			d3dElementDesc.InstanceDataStepRate = instanceDataStepRate;

			this->inputElementDescs.push_back(d3dElementDesc);
		}
	};

	class InputLayout : public rend::RefCounter<rend::Resource> {
		rend::RefCountPtr<ID3D11InputLayout> inputLayout_;
		rend::VertexShaderHandle vertexShader_;

		rend::InputLayoutDesc inputLayoutDesc_;
	public:
		[[nodiscard]] bool init(const rend::InputLayoutDesc& inputElementDescs, rend::VertexShader* vertexShader);

		[[nodiscard]] rend::RefCountPtr<ID3D11InputLayout> getInputLayout() const { return this->inputLayout_; }
		[[nodiscard]] rend::InputLayoutDesc getInputLayoutDesc() const { return this->inputLayoutDesc_; }
	};

	typedef rend::RefCountPtr<rend::InputLayout> InputLayoutHandle;
}