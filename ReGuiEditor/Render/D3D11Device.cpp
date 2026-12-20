#include "D3D11Device.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "Common/RefCounter.hpp"

#include <Windows.h>
#include <cstdint>
#include <d3d11.h>
#include <d3d11sdklayers.h>
#include <d3dcommon.h>
#include <dxgi.h>
#include <dxgi1_3.h>
#include <dxgidebug.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")

bool rend::D3D11Device::createDevice(const DeviceOptions& options) {
	constexpr D3D_FEATURE_LEVEL featureLevels[] = {
		D3D_FEATURE_LEVEL_11_1,
		D3D_FEATURE_LEVEL_11_0,
		D3D_FEATURE_LEVEL_10_1,
		D3D_FEATURE_LEVEL_10_0,
	};

	UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
	if (options.videoSupport)
		flags |= D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
#if defined(_DEBUG) || defined(DEBUG)
	flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

	rend::RefCountPtr<ID3D11Device> device = nullptr;
	rend::RefCountPtr<ID3D11DeviceContext> deviceContext = nullptr;

	// Pre-11.1 runtimes reject a feature level array containing 11_1 with E_INVALIDARG.
	HRESULT result = E_FAIL;
	for (UINT skip = 0; skip <= 1; ++skip) {
		result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, featureLevels + skip, ARRAYSIZE(featureLevels) - skip, D3D11_SDK_VERSION, device.getAddressOf(), nullptr, deviceContext.getAddressOf());
		if (result != E_INVALIDARG)
			break;
	}

	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to create D3D11 device! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
		return false;
	}

	if (options.multithreadProtected) {
		rend::RefCountPtr<ID3D10Multithread> multithread = nullptr;
		result = device->QueryInterface(IID_PPV_ARGS(multithread.releaseAndGetAddressOf()));
		if (FAILED(result)) {
			LOG_ERROR(CATEGORY_RENDER, "Failed to query ID3D10Multithread interface! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
			return false;
		}

		multithread->SetMultithreadProtected(TRUE);
	}

	result = device->QueryInterface(IID_PPV_ARGS(this->device1_.releaseAndGetAddressOf()));
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to query ID3D11Device1 interface! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
		return false;
	}

	result = deviceContext->QueryInterface(IID_PPV_ARGS(this->deviceContext1_.releaseAndGetAddressOf()));
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to query ID3D11DeviceContext1 interface! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
		return false;
	}

	rend::RefCountPtr<IDXGIDevice> dxgiDevice = nullptr;
	result = this->device1_->QueryInterface(IID_PPV_ARGS(dxgiDevice.releaseAndGetAddressOf()));
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to query IDXGIDevice interface! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
		return false;
	}

	rend::RefCountPtr<IDXGIAdapter> dxgiAdapter = nullptr;
	result = dxgiDevice->GetAdapter(dxgiAdapter.getAddressOf());
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to get IDXGIAdapter from IDXGIDevice! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
		return false;
	}

	result = dxgiAdapter->QueryInterface(IID_PPV_ARGS(this->adapter3_.releaseAndGetAddressOf()));
	if (FAILED(result)) {
		LOG_ERROR(CATEGORY_RENDER, "Failed to query IDXGIAdapter3 interface! HRESULT: 0x{:08X}", static_cast<uint32_t>(result));
		return false;
	}

	return true;
}

rend::D3D11Device::~D3D11Device() {
	LOG_INFO(CATEGORY_RENDER, "Cleaning up renderer...");

	if (this->deviceContext1_) {
		this->deviceContext1_->ClearState();
		this->deviceContext1_->Flush();
		this->deviceContext1_.reset();
	}

	this->adapter3_.reset();

#if defined(_DEBUG) || defined(DEBUG)
	if (this->device1_) {
		rend::RefCountPtr<ID3D11Debug> debug = nullptr;
		if (SUCCEEDED(this->device1_->QueryInterface(IID_PPV_ARGS(debug.releaseAndGetAddressOf()))))
			debug->ReportLiveDeviceObjects(D3D11_RLDO_DETAIL | D3D11_RLDO_IGNORE_INTERNAL);

		rend::RefCountPtr<IDXGIDebug> dxgiDebug = nullptr;
		if (SUCCEEDED(DXGIGetDebugInterface1(0, IID_PPV_ARGS(dxgiDebug.releaseAndGetAddressOf()))))
			dxgiDebug->ReportLiveObjects(DXGI_DEBUG_ALL, static_cast<DXGI_DEBUG_RLO_FLAGS>(DXGI_DEBUG_RLO_DETAIL | DXGI_DEBUG_RLO_IGNORE_INTERNAL));
	}
#endif
}

bool rend::D3D11Device::init(const DeviceOptions& options) {
	LOG_INFO(CATEGORY_RENDER, "Initializing renderer...");

	return this->createDevice(options);
}