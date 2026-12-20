#pragma once
#include "GpuContext.hpp"

#include <cstdint>
#include <memory>
#include <string>

struct AVCodecContext;
struct AVFormatContext;
struct AVFrame;
struct AVPacket;
struct AVBufferRef;
struct SwsContext;

namespace video {
	struct ProbeInfo {
		int width = 0;
		int height = 0;
		double fps = 0.0;
		double duration = 0.0;
		bool hasAudio = false;
		std::string codec;
		bool hardwareDecode = false; // Whether D3D11VA supports the codec; the GPU may still refuse a stream.
	};

	// Reads the headers of a file without decoding it.
	[[nodiscard]] bool probe(const std::string& utf8Path, ProbeInfo& info, std::string& error);

	// Decodes the first video stream, on the GPU (D3D11VA) when it can and on the CPU otherwise.
	// The frame returned by next() stays valid until the next call to next().
	class Decoder {
		AVFormatContext* format_ = nullptr;
		AVCodecContext* codec_ = nullptr;
		AVBufferRef* hwDevice_ = nullptr;
		AVFrame* frame_ = nullptr;
		AVFrame* softwareFrame_ = nullptr;
		AVPacket* packet_ = nullptr;
		SwsContext* scaler_ = nullptr;

		GpuContext* gpu_ = nullptr;
		int streamIndex_ = -1;
		bool hardware_ = false;
		bool draining_ = false;
		bool finished_ = false;
		int framesProduced_ = 0;
		double firstPts_ = 0.0;

		rend::RefCountPtr<ID3D11Texture2D> uploadY_;
		rend::RefCountPtr<ID3D11Texture2D> uploadUV_;
		rend::RefCountPtr<ID3D11ShaderResourceView> uploadYView_;
		rend::RefCountPtr<ID3D11ShaderResourceView> uploadUVView_;
		int uploadWidth_ = 0;
		int uploadHeight_ = 0;
		bool uploadTenBit_ = false;

		[[nodiscard]] bool openCodec(bool allowHardware, std::string& error);
		void close();
		[[nodiscard]] bool receive(YuvFrame& output);
		[[nodiscard]] bool restartInSoftware();
		[[nodiscard]] bool wrapHardwareFrame(YuvFrame& output);
		[[nodiscard]] bool wrapSoftwareFrame(YuvFrame& output);
		static int chooseMatrix(const AVFrame& frame);
	public:
		Decoder() = default;
		~Decoder();

		Decoder(const Decoder&) = delete;
		Decoder& operator=(const Decoder&) = delete;

		[[nodiscard]] bool open(const std::string& utf8Path, GpuContext& gpu, bool forceSoftware, std::string& error);

		// False at the end of the stream.
		[[nodiscard]] bool next(YuvFrame& output);

		// Positions the stream at the last key frame at or before `seconds`.
		void seek(double seconds);

		[[nodiscard]] bool isHardware() const { return this->hardware_; }
		[[nodiscard]] int getWidth() const;
		[[nodiscard]] int getHeight() const;
		[[nodiscard]] double getDuration() const;
		[[nodiscard]] double getSourceFps() const;
		[[nodiscard]] bool hasAudio() const;
		[[nodiscard]] std::string getCodecName() const;
	};
}
