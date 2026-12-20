#pragma once
#include <Render/Common/RefCounter.hpp>
#include <Render/Renderer.hpp>

#include <Base/Cache/ICache.hpp>
#include <Base/FileSystem/IFileSystem.hpp>

#include <d3d11_1.h>

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace video {
	// An RGBA8 texture the converter works on. The UAV exists only when it is the target of a convert.
	struct GpuImage {
		rend::RefCountPtr<ID3D11Texture2D> texture;
		rend::RefCountPtr<ID3D11ShaderResourceView> srv;
		rend::RefCountPtr<ID3D11UnorderedAccessView> uav;
		int width = 0;
		int height = 0;
	};

	// A decoded video frame as two planes: luma and interleaved chroma.
	struct YuvFrame {
		rend::RefCountPtr<ID3D11ShaderResourceView> y;
		rend::RefCountPtr<ID3D11ShaderResourceView> uv;
		int width = 0;
		int height = 0;
		int textureWidth = 0; // Size of the planes, which can exceed the picture.
		int textureHeight = 0;
		int colourMatrix = 1; // 0 = BT.601, 1 = BT.709, 2 = BT.2020
		int transfer = 0; // 0 = SDR, 1 = PQ (HDR10)
		bool fullRange = false;
		bool tenBit = false;
		double pts = 0.0;
	};

	// Where two images differ, in blocks of DIFF_BLOCK pixels (row by row, `blocksX` x `blocksY`), and how much detail the second image has in each block. A picture costs
	// about as many bytes as it has detail (the sum of its luma gradients).
	struct DiffGrid {
		int blocksX = 0;
		int blocksY = 0;
		std::vector<uint8_t> changed;
		std::vector<uint32_t> activity;
	};

	inline constexpr int DIFF_BLOCK = 16;

	// The converter's own D3D11 device (a second Renderer with video support and multithread protection) and the compute kernels on it.
	class GpuContext {
		std::unique_ptr<rend::Renderer> renderer_;
		ID3D11Device* device_ = nullptr;
		ID3D11DeviceContext* context_ = nullptr;
		std::mutex mutex_;

		rend::RefCountPtr<ID3D11ComputeShader> convertShader_;
		rend::RefCountPtr<ID3D11ComputeShader> ssimShader_;
		rend::RefCountPtr<ID3D11SamplerState> linearSampler_;
		rend::RefCountPtr<ID3D11Buffer> convertParams_;
		rend::RefCountPtr<ID3D11Buffer> ssimParams_;
		rend::RefCountPtr<ID3D11Buffer> ssimResult_;
		rend::RefCountPtr<ID3D11UnorderedAccessView> ssimResultUav_;
		rend::RefCountPtr<ID3D11Buffer> ssimStaging_;
		rend::RefCountPtr<ID3D11ComputeShader> diffShader_;
		rend::RefCountPtr<ID3D11Buffer> diffParams_;
		UINT diffElements_ = 0;
		rend::RefCountPtr<ID3D11Buffer> diffResult_;
		rend::RefCountPtr<ID3D11UnorderedAccessView> diffResultUav_;
		rend::RefCountPtr<ID3D11Buffer> diffStaging_;

		rend::RefCountPtr<ID3D11Texture2D> staging_;
		int stagingWidth_ = 0;
		int stagingHeight_ = 0;

		GpuContext() = default;
		[[nodiscard]] bool initialize(base::IFileSystem& fileSystem, base::ICache& cache, std::string& error);
		[[nodiscard]] bool loadCompute(const char* path, rend::RefCountPtr<ID3D11ComputeShader>& output);
		[[nodiscard]] bool createImageLocked(int width, int height, bool uav, GpuImage& output);
	public:
		[[nodiscard]] static std::unique_ptr<GpuContext> create(base::IFileSystem& fileSystem, base::ICache& cache, std::string& error);

		[[nodiscard]] rend::Renderer& getRenderer() { return *this->renderer_; }
		[[nodiscard]] ID3D11Device* getDevice() const { return this->device_; }

		// The graphics card's own memory in MiB; 0 when unknown.
		[[nodiscard]] int getDedicatedVideoMemoryMiB();
		[[nodiscard]] ID3D11DeviceContext* getContext() const { return this->context_; }

		[[nodiscard]] GpuImage createImage(int width, int height, bool uav);

		// Scales `source` into `target` (the target needs a UAV).
		void convert(const YuvFrame& source, GpuImage& target);

		// Mean SSIM of the rectangle [x0, x1) x [y0, y1) of two images of the same size.
		[[nodiscard]] float ssim(const GpuImage& reference, const GpuImage& candidate, int x0, int y0, int x1, int y1);

		// Mean SSIM over the windows of several rectangles [x0, y0, x1, y1] (at most 256), in one pass.
		[[nodiscard]] float ssimRects(const GpuImage& reference, const GpuImage& candidate, const std::vector<std::array<int, 4>>& rects);

		void upload(GpuImage& image, const uint8_t* rgba, int width, int height);
		[[nodiscard]] bool readback(const GpuImage& image, int x, int y, int width, int height, std::vector<uint8_t>& output);
		void copyRegion(GpuImage& destination, int destinationX, int destinationY, const GpuImage& source);

		// Copies the rectangle [x, x + width) x [y, y + height) of `source` to the place in `destination`.
		void copyBox(GpuImage& destination, int destinationX, int destinationY, const GpuImage& source, int x, int y, int width, int height);

		// The blocks in which a colour channel of `a` and `b` (two images of the same size) differ by more than `threshold` (0 to 1).
		[[nodiscard]] bool diffGrid(const GpuImage& a, const GpuImage& b, float threshold, DiffGrid& grid);
	};
}
