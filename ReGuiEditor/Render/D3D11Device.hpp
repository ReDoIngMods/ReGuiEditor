#pragma once
#include "Common/RefCounter.hpp"

#include <d3d11_1.h>
#include <dxgi1_4.h>

namespace rend {
	struct DeviceOptions {
		bool videoSupport = false;
		bool multithreadProtected = false;
	};

	class D3D11Device {
		rend::RefCountPtr<ID3D11Device1> device1_;
		rend::RefCountPtr<ID3D11DeviceContext1> deviceContext1_;
		rend::RefCountPtr<IDXGIAdapter3> adapter3_;

		bool createDevice(const DeviceOptions& options);
	public:
		~D3D11Device();

		bool init(const DeviceOptions& options = {});

		rend::RefCountPtr<ID3D11Device1> getDevice1() const { return this->device1_; }
		rend::RefCountPtr<ID3D11DeviceContext1> getDeviceContext1() const { return this->deviceContext1_; }
		rend::RefCountPtr<IDXGIAdapter3> getAdapter3() const { return this->adapter3_; }
	};
}