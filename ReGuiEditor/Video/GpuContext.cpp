#include "GpuContext.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Render/Resources/Shaders/ShaderBlob.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
	struct ConvertParams {
		uint32_t dstWidth;
		uint32_t dstHeight;
		uint32_t matrix;
		uint32_t fullRange;
		float srcWidth;
		float srcHeight;
		float sampleScale;
		uint32_t transfer;
		float texWidth;
		float texHeight;
		float pad2[2];
	};

	struct SsimRect {
		uint32_t x0;
		uint32_t y0;
		uint32_t windowsX;
		uint32_t windowsY;
	};

	constexpr size_t SSIM_MAX_RECTS = 256;

	struct DiffParams {
		uint32_t width;
		uint32_t height;
		float threshold;
		uint32_t blocksX;
	};

	constexpr int SSIM_WINDOW = 8;
	constexpr int SSIM_STRIDE = 4;
}

std::unique_ptr<video::GpuContext> video::GpuContext::create(base::IFileSystem& fileSystem, base::ICache& cache, std::string& error) {
	std::unique_ptr<GpuContext> context(new GpuContext());
	if (!context->initialize(fileSystem, cache, error))
		return nullptr;

	return context;
}

bool video::GpuContext::loadCompute(const char* path, rend::RefCountPtr<ID3D11ComputeShader>& output) {
	const rend::ShaderBlobHandle blob = this->renderer_->getShaderManager().loadBlob(path, "csMain", {}, rend::ShaderType::Compute);
	if (!blob || !blob->getBlob())
		return false;

	const rend::RefCountPtr<ID3DBlob> bytecode = blob->getBlob();
	return SUCCEEDED(this->device_->CreateComputeShader(bytecode->GetBufferPointer(), bytecode->GetBufferSize(), nullptr, output.releaseAndGetAddressOf()));
}

bool video::GpuContext::initialize(base::IFileSystem& fileSystem, base::ICache& cache, std::string& error) {
	this->renderer_ = std::make_unique<rend::Renderer>(fileSystem, cache);
	if (!this->renderer_->init(rend::DeviceOptions{ .videoSupport = true, .multithreadProtected = true })) {
		error = "Could not create the video device";
		return false;
	}

	this->device_ = this->renderer_->getD3D11Device().getDevice1().get();
	this->context_ = this->renderer_->getD3D11Device().getDeviceContext1().get();

	if (!this->loadCompute("$RGE_DATA/Shaders/video_convert.hlsl", this->convertShader_) || !this->loadCompute("$RGE_DATA/Shaders/video_ssim.hlsl", this->ssimShader_) || !this->loadCompute("$RGE_DATA/Shaders/video_diff.hlsl", this->diffShader_)) {
		error = "Could not compile the video shaders";
		return false;
	}

	D3D11_SAMPLER_DESC samplerDesc = {};
	samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
	if (FAILED(this->device_->CreateSamplerState(&samplerDesc, this->linearSampler_.releaseAndGetAddressOf()))) {
		error = "Could not create a sampler";
		return false;
	}

	D3D11_BUFFER_DESC constantDesc = {};
	constantDesc.ByteWidth = 48;
	constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	if (FAILED(this->device_->CreateBuffer(&constantDesc, nullptr, this->convertParams_.releaseAndGetAddressOf()))) {
		error = "Could not create a constant buffer";
		return false;
	}

	constantDesc.ByteWidth = sizeof(SsimRect) * SSIM_MAX_RECTS;
	if (FAILED(this->device_->CreateBuffer(&constantDesc, nullptr, this->ssimParams_.releaseAndGetAddressOf()))) {
		error = "Could not create a constant buffer";
		return false;
	}

	D3D11_BUFFER_DESC resultDesc = {};
	resultDesc.ByteWidth = 8 * SSIM_MAX_RECTS;
	resultDesc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
	resultDesc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
	if (FAILED(this->device_->CreateBuffer(&resultDesc, nullptr, this->ssimResult_.releaseAndGetAddressOf()))) {
		error = "Could not create the SSIM result buffer";
		return false;
	}

	D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
	uavDesc.Format = DXGI_FORMAT_R32_TYPELESS;
	uavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
	uavDesc.Buffer.NumElements = 2 * SSIM_MAX_RECTS;
	uavDesc.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
	if (FAILED(this->device_->CreateUnorderedAccessView(this->ssimResult_, &uavDesc, this->ssimResultUav_.releaseAndGetAddressOf()))) {
		error = "Could not create the SSIM result view";
		return false;
	}

	D3D11_BUFFER_DESC stagingDesc = {};
	stagingDesc.ByteWidth = 8 * SSIM_MAX_RECTS;
	stagingDesc.Usage = D3D11_USAGE_STAGING;
	stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	if (FAILED(this->device_->CreateBuffer(&stagingDesc, nullptr, this->ssimStaging_.releaseAndGetAddressOf()))) {
		error = "Could not create the SSIM staging buffer";
		return false;
	}

	// The difference kernel's parameters; its result buffers depend on the picture size and are made when first needed.
	constantDesc.ByteWidth = sizeof(DiffParams);
	if (FAILED(this->device_->CreateBuffer(&constantDesc, nullptr, this->diffParams_.releaseAndGetAddressOf()))) {
		error = "Could not create a constant buffer";
		return false;
	}

	return true;
}

bool video::GpuContext::createImageLocked(int width, int height, bool uav, GpuImage& output) {
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = static_cast<UINT>(width);
	desc.Height = static_cast<UINT>(height);
	desc.MipLevels = 1;
	desc.ArraySize = 1;
	desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	desc.SampleDesc.Count = 1;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (uav ? D3D11_BIND_UNORDERED_ACCESS : 0);

	GpuImage image;
	image.width = width;
	image.height = height;
	if (FAILED(this->device_->CreateTexture2D(&desc, nullptr, image.texture.releaseAndGetAddressOf())))
		return false;

	if (FAILED(this->device_->CreateShaderResourceView(image.texture, nullptr, image.srv.releaseAndGetAddressOf())))
		return false;

	if (uav && FAILED(this->device_->CreateUnorderedAccessView(image.texture, nullptr, image.uav.releaseAndGetAddressOf())))
		return false;

	output = std::move(image);
	return true;
}

video::GpuImage video::GpuContext::createImage(int width, int height, bool uav) {
	std::lock_guard lock(this->mutex_);

	GpuImage image;
	if (!this->createImageLocked(width, height, uav, image))
		LOG_ERROR(CATEGORY_VIDEO, "Could not create a {}x{} texture.", width, height);

	return image;
}

void video::GpuContext::convert(const YuvFrame& source, GpuImage& target) {
	std::lock_guard lock(this->mutex_);

	const ConvertParams params = {
		static_cast<uint32_t>(target.width), static_cast<uint32_t>(target.height),
		static_cast<uint32_t>(source.colourMatrix), source.fullRange ? 1u : 0u,
		static_cast<float>(source.width), static_cast<float>(source.height),
		source.tenBit ? 65535.0f / 65472.0f : 1.0f, static_cast<uint32_t>(source.transfer),
		static_cast<float>(source.textureWidth), static_cast<float>(source.textureHeight), { 0.0f, 0.0f }
	};
	this->context_->UpdateSubresource(this->convertParams_, 0, nullptr, &params, 0, 0);

	ID3D11ShaderResourceView* views[] = { source.y.get(), source.uv.get() };
	ID3D11UnorderedAccessView* uavs[] = { target.uav.get() };
	ID3D11Buffer* buffers[] = { this->convertParams_.get() };
	ID3D11SamplerState* samplers[] = { this->linearSampler_.get() };

	this->context_->CSSetShader(this->convertShader_, nullptr, 0);
	this->context_->CSSetConstantBuffers(0, 1, buffers);
	this->context_->CSSetSamplers(0, 1, samplers);
	this->context_->CSSetShaderResources(0, 2, views);
	this->context_->CSSetUnorderedAccessViews(0, 1, uavs, nullptr);
	this->context_->Dispatch(static_cast<UINT>((target.width + 7) / 8), static_cast<UINT>((target.height + 7) / 8), 1);

	ID3D11ShaderResourceView* noViews[2] = {};
	ID3D11UnorderedAccessView* noUavs[1] = {};
	this->context_->CSSetShaderResources(0, 2, noViews);
	this->context_->CSSetUnorderedAccessViews(0, 1, noUavs, nullptr);
}

float video::GpuContext::ssim(const GpuImage& reference, const GpuImage& candidate, int x0, int y0, int x1, int y1) {
	return this->ssimRects(reference, candidate, { { x0, y0, x1, y1 } });
}

float video::GpuContext::ssimRects(const GpuImage& reference, const GpuImage& candidate, const std::vector<std::array<int, 4>>& rects) {
	std::vector<SsimRect> windows;
	int maxWindowsX = 0;
	int maxWindowsY = 0;
	// A sheet with more tiles than one dispatch takes is measured on an even sample of them.
	const size_t step = (rects.size() + SSIM_MAX_RECTS - 1) / SSIM_MAX_RECTS;
	for (size_t index = 0; index < rects.size(); index += std::max<size_t>(step, 1)) {
		const std::array<int, 4>& rect = rects[index];
		const int windowsX = (rect[2] - rect[0] - SSIM_WINDOW) / SSIM_STRIDE + 1;
		const int windowsY = (rect[3] - rect[1] - SSIM_WINDOW) / SSIM_STRIDE + 1;
		if (windowsX < 1 || windowsY < 1 || windows.size() >= SSIM_MAX_RECTS)
			continue;

		windows.push_back({ static_cast<uint32_t>(rect[0]), static_cast<uint32_t>(rect[1]), static_cast<uint32_t>(windowsX), static_cast<uint32_t>(windowsY) });
		maxWindowsX = std::max(maxWindowsX, windowsX);
		maxWindowsY = std::max(maxWindowsY, windowsY);
	}

	if (windows.empty())
		return 1.0f;

	const size_t used = windows.size();
	std::lock_guard lock(this->mutex_);

	const uint32_t zero[4] = {};
	this->context_->ClearUnorderedAccessViewUint(this->ssimResultUav_, zero);

	// The whole constant buffer is replaced (a constant buffer cannot be updated in part); the entries after the last rectangle are not read.
	windows.resize(SSIM_MAX_RECTS);
	this->context_->UpdateSubresource(this->ssimParams_, 0, nullptr, windows.data(), 0, 0);

	ID3D11ShaderResourceView* views[] = { reference.srv.get(), candidate.srv.get() };
	ID3D11UnorderedAccessView* uavs[] = { this->ssimResultUav_.get() };
	ID3D11Buffer* buffers[] = { this->ssimParams_.get() };

	this->context_->CSSetShader(this->ssimShader_, nullptr, 0);
	this->context_->CSSetConstantBuffers(0, 1, buffers);
	this->context_->CSSetShaderResources(0, 2, views);
	this->context_->CSSetUnorderedAccessViews(0, 1, uavs, nullptr);
	this->context_->Dispatch(static_cast<UINT>((maxWindowsX + 7) / 8), static_cast<UINT>((maxWindowsY + 7) / 8), static_cast<UINT>(used));

	ID3D11ShaderResourceView* noViews[2] = {};
	ID3D11UnorderedAccessView* noUavs[1] = {};
	this->context_->CSSetShaderResources(0, 2, noViews);
	this->context_->CSSetUnorderedAccessViews(0, 1, noUavs, nullptr);

	this->context_->CopyResource(this->ssimStaging_, this->ssimResult_);

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if (FAILED(this->context_->Map(this->ssimStaging_, 0, D3D11_MAP_READ, 0, &mapped)))
		return 0.0f;

	const uint32_t* values = static_cast<const uint32_t*>(mapped.pData);
	double sum = 0.0;
	double count = 0.0;
	for (size_t index = 0; index < used; ++index) {
		sum += static_cast<double>(values[index * 2]);
		count += static_cast<double>(values[index * 2 + 1]);
	}

	this->context_->Unmap(this->ssimStaging_, 0);

	return count > 0.0 ? static_cast<float>(sum / (count * 1000.0)) : 1.0f;
}

void video::GpuContext::upload(GpuImage& image, const uint8_t* rgba, int width, int height) {
	std::lock_guard lock(this->mutex_);

	const D3D11_BOX box = { 0, 0, 0, static_cast<UINT>(width), static_cast<UINT>(height), 1 };
	this->context_->UpdateSubresource(image.texture, 0, &box, rgba, static_cast<UINT>(width) * 4, 0);
}

bool video::GpuContext::readback(const GpuImage& image, int x, int y, int width, int height, std::vector<uint8_t>& output) {
	std::lock_guard lock(this->mutex_);

	if (!this->staging_ || this->stagingWidth_ < width || this->stagingHeight_ < height) {
		this->stagingWidth_ = std::max(this->stagingWidth_, width);
		this->stagingHeight_ = std::max(this->stagingHeight_, height);

		D3D11_TEXTURE2D_DESC desc = {};
		desc.Width = static_cast<UINT>(this->stagingWidth_);
		desc.Height = static_cast<UINT>(this->stagingHeight_);
		desc.MipLevels = 1;
		desc.ArraySize = 1;
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		desc.SampleDesc.Count = 1;
		desc.Usage = D3D11_USAGE_STAGING;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (FAILED(this->device_->CreateTexture2D(&desc, nullptr, this->staging_.releaseAndGetAddressOf())))
			return false;
	}

	const D3D11_BOX box = { static_cast<UINT>(x), static_cast<UINT>(y), 0, static_cast<UINT>(x + width), static_cast<UINT>(y + height), 1 };
	this->context_->CopySubresourceRegion(this->staging_, 0, 0, 0, 0, image.texture, 0, &box);

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if (FAILED(this->context_->Map(this->staging_, 0, D3D11_MAP_READ, 0, &mapped)))
		return false;

	output.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
	for (int row = 0; row < height; ++row)
		std::memcpy(output.data() + static_cast<size_t>(row) * static_cast<size_t>(width) * 4, static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(row) * mapped.RowPitch, static_cast<size_t>(width) * 4);

	this->context_->Unmap(this->staging_, 0);
	return true;
}

void video::GpuContext::copyRegion(GpuImage& destination, int destinationX, int destinationY, const GpuImage& source) {
	std::lock_guard lock(this->mutex_);

	this->context_->CopySubresourceRegion(destination.texture, 0, static_cast<UINT>(destinationX), static_cast<UINT>(destinationY), 0, source.texture, 0, nullptr);
}

void video::GpuContext::copyBox(GpuImage& destination, int destinationX, int destinationY, const GpuImage& source, int x, int y, int width, int height) {
	std::lock_guard lock(this->mutex_);

	const D3D11_BOX box = { static_cast<UINT>(x), static_cast<UINT>(y), 0, static_cast<UINT>(x + width), static_cast<UINT>(y + height), 1 };
	this->context_->CopySubresourceRegion(destination.texture, 0, static_cast<UINT>(destinationX), static_cast<UINT>(destinationY), 0, source.texture, 0, &box);
}

bool video::GpuContext::diffGrid(const GpuImage& a, const GpuImage& b, float threshold, DiffGrid& grid) {
	std::lock_guard lock(this->mutex_);

	const int blocksX = (a.width + DIFF_BLOCK - 1) / DIFF_BLOCK;
	const int blocksY = (a.height + DIFF_BLOCK - 1) / DIFF_BLOCK;
	const UINT elements = static_cast<UINT>(static_cast<size_t>(blocksX) * blocksY);

	if (this->diffElements_ != elements) {
		D3D11_BUFFER_DESC resultDesc = {};
		resultDesc.ByteWidth = elements * 4;
		resultDesc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
		resultDesc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;

		D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
		uavDesc.Format = DXGI_FORMAT_R32_TYPELESS;
		uavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
		uavDesc.Buffer.NumElements = elements;
		uavDesc.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;

		D3D11_BUFFER_DESC stagingDesc = {};
		stagingDesc.ByteWidth = elements * 4;
		stagingDesc.Usage = D3D11_USAGE_STAGING;
		stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

		this->diffElements_ = 0;
		if (FAILED(this->device_->CreateBuffer(&resultDesc, nullptr, this->diffResult_.releaseAndGetAddressOf()))
			|| FAILED(this->device_->CreateUnorderedAccessView(this->diffResult_, &uavDesc, this->diffResultUav_.releaseAndGetAddressOf()))
			|| FAILED(this->device_->CreateBuffer(&stagingDesc, nullptr, this->diffStaging_.releaseAndGetAddressOf()))) {
			LOG_ERROR(CATEGORY_VIDEO, "Could not create the difference buffers.");
			return false;
		}

		this->diffElements_ = elements;
	}

	const uint32_t zero[4] = {};
	this->context_->ClearUnorderedAccessViewUint(this->diffResultUav_, zero);

	const DiffParams params = { static_cast<uint32_t>(a.width), static_cast<uint32_t>(a.height), threshold, static_cast<uint32_t>(blocksX) };
	this->context_->UpdateSubresource(this->diffParams_, 0, nullptr, &params, 0, 0);

	ID3D11ShaderResourceView* views[] = { a.srv.get(), b.srv.get() };
	ID3D11UnorderedAccessView* uavs[] = { this->diffResultUav_.get() };
	ID3D11Buffer* buffers[] = { this->diffParams_.get() };

	this->context_->CSSetShader(this->diffShader_, nullptr, 0);
	this->context_->CSSetConstantBuffers(0, 1, buffers);
	this->context_->CSSetShaderResources(0, 2, views);
	this->context_->CSSetUnorderedAccessViews(0, 1, uavs, nullptr);
	this->context_->Dispatch(static_cast<UINT>((a.width + DIFF_BLOCK - 1) / DIFF_BLOCK), static_cast<UINT>((a.height + DIFF_BLOCK - 1) / DIFF_BLOCK), 1);

	ID3D11ShaderResourceView* noViews[2] = {};
	ID3D11UnorderedAccessView* noUavs[1] = {};
	this->context_->CSSetShaderResources(0, 2, noViews);
	this->context_->CSSetUnorderedAccessViews(0, 1, noUavs, nullptr);

	this->context_->CopyResource(this->diffStaging_, this->diffResult_);

	D3D11_MAPPED_SUBRESOURCE mapped = {};
	if (FAILED(this->context_->Map(this->diffStaging_, 0, D3D11_MAP_READ, 0, &mapped)))
		return false;

	const uint32_t* values = static_cast<const uint32_t*>(mapped.pData);
	const size_t count = static_cast<size_t>(blocksX) * blocksY;
	grid.blocksX = blocksX;
	grid.blocksY = blocksY;
	grid.changed.resize(count);
	grid.activity.resize(count);
	for (size_t index = 0; index < count; ++index) {
		grid.changed[index] = (values[index] & 0x80000000u) != 0 ? 1 : 0;
		grid.activity[index] = values[index] & 0x7FFFFFFFu;
	}

	this->context_->Unmap(this->diffStaging_, 0);
	return true;
}

int video::GpuContext::getDedicatedVideoMemoryMiB() {
	const auto adapter = this->renderer_->getD3D11Device().getAdapter3();
	DXGI_ADAPTER_DESC description = {};
	if (!adapter || FAILED(adapter->GetDesc(&description)))
		return 0;

	return static_cast<int>(description.DedicatedVideoMemory / (1024 * 1024));
}
