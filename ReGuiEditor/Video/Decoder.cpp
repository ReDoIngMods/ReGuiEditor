#include "Decoder.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

#include <algorithm>

namespace {
	std::string describeError(int code) {
		char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
		av_strerror(code, buffer, sizeof(buffer));
		return buffer;
	}

	AVPixelFormat getFormat(AVCodecContext* context, const AVPixelFormat* formats) {
		for (const AVPixelFormat* format = formats; *format != AV_PIX_FMT_NONE; ++format) {
			if (*format != AV_PIX_FMT_D3D11)
				continue;

			AVBufferRef* frames = nullptr;
			if (avcodec_get_hw_frames_parameters(context, context->hw_device_ctx, AV_PIX_FMT_D3D11, &frames) < 0)
				break;

			AVHWFramesContext* framesContext = reinterpret_cast<AVHWFramesContext*>(frames->data);
			AVD3D11VAFramesContext* d3dFrames = static_cast<AVD3D11VAFramesContext*>(framesContext->hwctx);
			d3dFrames->BindFlags |= D3D11_BIND_DECODER | D3D11_BIND_SHADER_RESOURCE;
			framesContext->initial_pool_size += 4;

			if (av_hwframe_ctx_init(frames) < 0) {
				av_buffer_unref(&frames);
				break;
			}

			context->hw_frames_ctx = frames;
			return AV_PIX_FMT_D3D11;
		}

		for (const AVPixelFormat* format = formats; *format != AV_PIX_FMT_NONE; ++format) {
			const AVPixFmtDescriptor* descriptor = av_pix_fmt_desc_get(*format);
			if (descriptor && !(descriptor->flags & AV_PIX_FMT_FLAG_HWACCEL))
				return *format;
		}

		return AV_PIX_FMT_NONE;
	}
}

bool video::probe(const std::string& utf8Path, ProbeInfo& info, std::string& error) {
	AVFormatContext* format = nullptr;
	int result = avformat_open_input(&format, utf8Path.c_str(), nullptr, nullptr);
	if (result < 0) {
		error = "Could not open " + utf8Path + ": " + describeError(result);
		return false;
	}

	if (avformat_find_stream_info(format, nullptr) < 0) {
		avformat_close_input(&format);
		error = "Could not read the streams of " + utf8Path;
		return false;
	}

	const int index = av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
	if (index < 0) {
		avformat_close_input(&format);
		error = "The file has no video stream";
		return false;
	}

	AVStream* stream = format->streams[index];
	info.width = stream->codecpar->width;
	info.height = stream->codecpar->height;
	const AVRational rate = av_guess_frame_rate(format, stream, nullptr);
	info.fps = rate.den > 0 ? av_q2d(rate) : 0.0;
	info.duration = format->duration != AV_NOPTS_VALUE ? static_cast<double>(format->duration) / AV_TIME_BASE : 0.0;
	info.codec = avcodec_get_name(stream->codecpar->codec_id);

	for (unsigned int streamIndex = 0; streamIndex < format->nb_streams; ++streamIndex) {
		if (format->streams[streamIndex]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO)
			info.hasAudio = true;
	}

	if (const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id)) {
		for (int configIndex = 0;; ++configIndex) {
			const AVCodecHWConfig* config = avcodec_get_hw_config(codec, configIndex);
			if (!config)
				break;

			if (config->device_type == AV_HWDEVICE_TYPE_D3D11VA && (config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX))
				info.hardwareDecode = true;
		}
	}

	avformat_close_input(&format);
	return true;
}

video::Decoder::~Decoder() {
	this->close();
	if (this->format_)
		avformat_close_input(&this->format_);
}

void video::Decoder::close() {
	this->uploadYView_.reset();
	this->uploadUVView_.reset();
	this->uploadY_.reset();
	this->uploadUV_.reset();
	this->uploadWidth_ = this->uploadHeight_ = 0;

	if (this->scaler_) {
		sws_freeContext(this->scaler_);
		this->scaler_ = nullptr;
	}

	av_frame_free(&this->frame_);
	av_frame_free(&this->softwareFrame_);
	av_packet_free(&this->packet_);
	avcodec_free_context(&this->codec_);
	av_buffer_unref(&this->hwDevice_);
}

bool video::Decoder::open(const std::string& utf8Path, GpuContext& gpu, bool forceSoftware, std::string& error) {
	this->gpu_ = &gpu;

	int result = avformat_open_input(&this->format_, utf8Path.c_str(), nullptr, nullptr);
	if (result < 0) {
		error = "Could not open " + utf8Path + ": " + describeError(result);
		return false;
	}

	if (avformat_find_stream_info(this->format_, nullptr) < 0) {
		error = "Could not read the streams of " + utf8Path;
		return false;
	}

	this->streamIndex_ = av_find_best_stream(this->format_, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
	if (this->streamIndex_ < 0) {
		error = "The file has no video stream";
		return false;
	}

	const AVStream* stream = this->format_->streams[this->streamIndex_];
	this->firstPts_ = stream->start_time != AV_NOPTS_VALUE ? static_cast<double>(stream->start_time) * av_q2d(stream->time_base) : 0.0;

	return this->openCodec(!forceSoftware, error);
}

bool video::Decoder::restartInSoftware() {
	LOG_WARNING(CATEGORY_VIDEO, "Hardware decoding produced no frames; falling back to the CPU.");

	this->close();
	av_seek_frame(this->format_, -1, 0, AVSEEK_FLAG_BACKWARD);

	std::string error;
	if (!this->openCodec(false, error)) {
		LOG_ERROR(CATEGORY_VIDEO, "{}", error);
		return false;
	}

	return true;
}

bool video::Decoder::openCodec(bool allowHardware, std::string& error) {
	const AVStream* stream = this->format_->streams[this->streamIndex_];
	const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
	if (!codec) {
		error = "No decoder for the video codec";
		return false;
	}

	bool hardware = false;
	if (allowHardware) {
		for (int index = 0;; ++index) {
			const AVCodecHWConfig* config = avcodec_get_hw_config(codec, index);
			if (!config)
				break;

			if (config->device_type == AV_HWDEVICE_TYPE_D3D11VA && (config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)) {
				hardware = true;
				break;
			}
		}
	}

	this->codec_ = avcodec_alloc_context3(codec);
	if (!this->codec_ || avcodec_parameters_to_context(this->codec_, stream->codecpar) < 0) {
		error = "Could not create the decoder";
		return false;
	}

	if (hardware) {
		this->hwDevice_ = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA);
		AVHWDeviceContext* deviceContext = this->hwDevice_ ? reinterpret_cast<AVHWDeviceContext*>(this->hwDevice_->data) : nullptr;
		if (deviceContext) {
			AVD3D11VADeviceContext* d3dDevice = static_cast<AVD3D11VADeviceContext*>(deviceContext->hwctx);
			d3dDevice->device = this->gpu_->getDevice();
			d3dDevice->device->AddRef(); // FFmpeg releases it.
			if (av_hwdevice_ctx_init(this->hwDevice_) < 0)
				av_buffer_unref(&this->hwDevice_);
		}

		if (this->hwDevice_) {
			this->codec_->hw_device_ctx = av_buffer_ref(this->hwDevice_);
			this->codec_->get_format = getFormat;
		}
	}

	if (!this->hwDevice_) {
		this->codec_->thread_count = 0;
		this->codec_->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
	}

	const int result = avcodec_open2(this->codec_, codec, nullptr);
	if (result < 0) {
		error = "Could not open the video decoder: " + describeError(result);
		return false;
	}

	this->frame_ = av_frame_alloc();
	this->softwareFrame_ = av_frame_alloc();
	this->packet_ = av_packet_alloc();
	this->draining_ = false;
	this->finished_ = false;
	this->hardware_ = false; // Set from the first frame.
	return true;
}

int video::Decoder::chooseMatrix(const AVFrame& frame) {
	switch (frame.colorspace) {
	case AVCOL_SPC_BT709: return 1;
	case AVCOL_SPC_BT470BG:
	case AVCOL_SPC_SMPTE170M:
	case AVCOL_SPC_SMPTE240M: return 0;
	case AVCOL_SPC_BT2020_NCL:
	case AVCOL_SPC_BT2020_CL: return 2;
	default: return frame.height >= 720 ? 1 : 0;
	}
}

int video::Decoder::getWidth() const {
	return this->format_ ? this->format_->streams[this->streamIndex_]->codecpar->width : 0;
}

int video::Decoder::getHeight() const {
	return this->format_ ? this->format_->streams[this->streamIndex_]->codecpar->height : 0;
}

double video::Decoder::getDuration() const {
	if (!this->format_)
		return 0.0;

	if (this->format_->duration != AV_NOPTS_VALUE)
		return static_cast<double>(this->format_->duration) / AV_TIME_BASE;

	const AVStream* stream = this->format_->streams[this->streamIndex_];
	return stream->duration != AV_NOPTS_VALUE ? static_cast<double>(stream->duration) * av_q2d(stream->time_base) : 0.0;
}

double video::Decoder::getSourceFps() const {
	if (!this->format_)
		return 0.0;

	AVStream* stream = this->format_->streams[this->streamIndex_];
	const AVRational rate = av_guess_frame_rate(this->format_, stream, nullptr);
	return rate.den > 0 ? av_q2d(rate) : 0.0;
}

bool video::Decoder::hasAudio() const {
	if (!this->format_)
		return false;

	for (unsigned int index = 0; index < this->format_->nb_streams; ++index) {
		if (this->format_->streams[index]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO)
			return true;
	}

	return false;
}

std::string video::Decoder::getCodecName() const {
	return this->format_ ? avcodec_get_name(this->format_->streams[this->streamIndex_]->codecpar->codec_id) : "";
}

void video::Decoder::seek(double seconds) {
	if (!this->format_ || seconds <= 0.0)
		return;

	av_seek_frame(this->format_, -1, static_cast<int64_t>(seconds * AV_TIME_BASE), AVSEEK_FLAG_BACKWARD);
	avcodec_flush_buffers(this->codec_);
	this->draining_ = false;
	this->finished_ = false;
}

bool video::Decoder::next(YuvFrame& output) {
	if (this->finished_)
		return false;

	av_frame_unref(this->frame_);
	if (this->receive(output)) {
		++this->framesProduced_;
		return true;
	}

	// A hardware decode that failed before producing any frame: retry once on the CPU.
	if (this->framesProduced_ == 0 && this->hwDevice_ && this->restartInSoftware()) {
		if (this->receive(output)) {
			++this->framesProduced_;
			return true;
		}
	}

	return false;
}

bool video::Decoder::receive(YuvFrame& output) {
	while (true) {
		const int received = avcodec_receive_frame(this->codec_, this->frame_);
		if (received == 0) {
			const bool wrapped = this->frame_->format == AV_PIX_FMT_D3D11 ? this->wrapHardwareFrame(output) : this->wrapSoftwareFrame(output);
			if (!wrapped) {
				this->finished_ = true;
				return false;
			}

			return true;
		}

		if (received == AVERROR_EOF) {
			this->finished_ = true;
			return false;
		}

		if (received != AVERROR(EAGAIN)) {
			LOG_ERROR(CATEGORY_VIDEO, "Decode error: {}", describeError(received));
			this->finished_ = true;
			return false;
		}

		if (this->draining_) {
			this->finished_ = true;
			return false;
		}

		const int read = av_read_frame(this->format_, this->packet_);
		if (read < 0) {
			this->draining_ = true;
			(void)avcodec_send_packet(this->codec_, nullptr);
			continue;
		}

		if (this->packet_->stream_index == this->streamIndex_) {
			const int sent = avcodec_send_packet(this->codec_, this->packet_);
			if (sent < 0 && sent != AVERROR(EAGAIN) && sent != AVERROR_INVALIDDATA)
				LOG_WARNING(CATEGORY_VIDEO, "Could not send a packet to the decoder: {}", describeError(sent));
		}

		av_packet_unref(this->packet_);
	}
}

bool video::Decoder::wrapHardwareFrame(YuvFrame& output) {
	ID3D11Texture2D* texture = reinterpret_cast<ID3D11Texture2D*>(this->frame_->data[0]);
	const UINT slice = static_cast<UINT>(reinterpret_cast<intptr_t>(this->frame_->data[1]));

	D3D11_TEXTURE2D_DESC textureDesc = {};
	texture->GetDesc(&textureDesc);
	const bool tenBit = textureDesc.Format == DXGI_FORMAT_P010;

	const auto makeView = [&](DXGI_FORMAT format, rend::RefCountPtr<ID3D11ShaderResourceView>& view) -> bool {
		D3D11_SHADER_RESOURCE_VIEW_DESC desc = {};
		desc.Format = format;
		if (textureDesc.ArraySize > 1) {
			desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
			desc.Texture2DArray.MostDetailedMip = 0;
			desc.Texture2DArray.MipLevels = 1;
			desc.Texture2DArray.FirstArraySlice = slice;
			desc.Texture2DArray.ArraySize = 1;
		} else {
			desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
			desc.Texture2D.MipLevels = 1;
		}

		return SUCCEEDED(this->gpu_->getDevice()->CreateShaderResourceView(texture, &desc, view.releaseAndGetAddressOf()));
	};

	if (!makeView(tenBit ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_R8_UNORM, output.y) || !makeView(tenBit ? DXGI_FORMAT_R16G16_UNORM : DXGI_FORMAT_R8G8_UNORM, output.uv)) {
		LOG_ERROR(CATEGORY_VIDEO, "Could not create views of a decoded frame.");
		return false;
	}

	this->hardware_ = true;
	output.width = this->frame_->width;
	output.height = this->frame_->height;
	output.textureWidth = static_cast<int>(textureDesc.Width);
	output.textureHeight = static_cast<int>(textureDesc.Height);
	output.colourMatrix = chooseMatrix(*this->frame_);
	output.transfer = this->frame_->color_trc == AVCOL_TRC_SMPTE2084 ? 1 : 0;
	output.fullRange = this->frame_->color_range == AVCOL_RANGE_JPEG;
	output.tenBit = tenBit;

	const AVStream* stream = this->format_->streams[this->streamIndex_];
	const int64_t timestamp = this->frame_->best_effort_timestamp;
	output.pts = timestamp == AV_NOPTS_VALUE ? 0.0 : static_cast<double>(timestamp) * av_q2d(stream->time_base) - this->firstPts_;
	return true;
}

bool video::Decoder::wrapSoftwareFrame(YuvFrame& output) {
	const AVPixFmtDescriptor* descriptor = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(this->frame_->format));
	if (!descriptor) {
		LOG_ERROR(CATEGORY_VIDEO, "Unknown pixel format in a decoded frame.");
		return false;
	}

	const bool tenBit = descriptor->comp[0].depth > 8;
	const AVPixelFormat target = tenBit ? AV_PIX_FMT_P010LE : AV_PIX_FMT_NV12;
	const int width = this->frame_->width;
	const int height = this->frame_->height;
	const bool fullRange = this->frame_->color_range == AVCOL_RANGE_JPEG || this->frame_->format == AV_PIX_FMT_YUVJ420P || this->frame_->format == AV_PIX_FMT_YUVJ422P || this->frame_->format == AV_PIX_FMT_YUVJ444P;

	if (this->softwareFrame_->width != width || this->softwareFrame_->height != height || this->softwareFrame_->format != target) {
		av_frame_unref(this->softwareFrame_);
		this->softwareFrame_->width = width;
		this->softwareFrame_->height = height;
		this->softwareFrame_->format = target;
		if (av_frame_get_buffer(this->softwareFrame_, 32) < 0) {
			LOG_ERROR(CATEGORY_VIDEO, "Could not allocate a conversion frame.");
			return false;
		}
	}

	this->scaler_ = sws_getCachedContext(this->scaler_, width, height, static_cast<AVPixelFormat>(this->frame_->format), width, height, target, SWS_BILINEAR, nullptr, nullptr, nullptr);
	if (!this->scaler_) {
		LOG_ERROR(CATEGORY_VIDEO, "Could not create a pixel format converter.");
		return false;
	}

	// Keep the range of the source: the shader converts it.
	const int* coefficients = sws_getCoefficients(SWS_CS_DEFAULT);
	sws_setColorspaceDetails(this->scaler_, coefficients, fullRange ? 1 : 0, coefficients, fullRange ? 1 : 0, 0, 1 << 16, 1 << 16);

	if (av_frame_make_writable(this->softwareFrame_) < 0 || sws_scale(this->scaler_, this->frame_->data, this->frame_->linesize, 0, height, this->softwareFrame_->data, this->softwareFrame_->linesize) <= 0) {
		LOG_ERROR(CATEGORY_VIDEO, "Pixel format conversion failed.");
		return false;
	}

	ID3D11Device* device = this->gpu_->getDevice();
	if (!this->uploadY_ || this->uploadWidth_ != width || this->uploadHeight_ != height || this->uploadTenBit_ != tenBit) {
		this->uploadYView_.reset();
		this->uploadUVView_.reset();

		D3D11_TEXTURE2D_DESC desc = {};
		desc.Width = static_cast<UINT>(width);
		desc.Height = static_cast<UINT>(height);
		desc.MipLevels = 1;
		desc.ArraySize = 1;
		desc.Format = tenBit ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_R8_UNORM;
		desc.SampleDesc.Count = 1;
		desc.Usage = D3D11_USAGE_DEFAULT;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		if (FAILED(device->CreateTexture2D(&desc, nullptr, this->uploadY_.releaseAndGetAddressOf())) || FAILED(device->CreateShaderResourceView(this->uploadY_, nullptr, this->uploadYView_.releaseAndGetAddressOf()))) {
			LOG_ERROR(CATEGORY_VIDEO, "Could not create the luma upload texture.");
			return false;
		}

		desc.Width = static_cast<UINT>((width + 1) / 2);
		desc.Height = static_cast<UINT>((height + 1) / 2);
		desc.Format = tenBit ? DXGI_FORMAT_R16G16_UNORM : DXGI_FORMAT_R8G8_UNORM;
		if (FAILED(device->CreateTexture2D(&desc, nullptr, this->uploadUV_.releaseAndGetAddressOf())) || FAILED(device->CreateShaderResourceView(this->uploadUV_, nullptr, this->uploadUVView_.releaseAndGetAddressOf()))) {
			LOG_ERROR(CATEGORY_VIDEO, "Could not create the chroma upload texture.");
			return false;
		}

		this->uploadWidth_ = width;
		this->uploadHeight_ = height;
		this->uploadTenBit_ = tenBit;
	}

	{
		// The immediate context is not thread safe on its own, but the device is multithread protected, which covers a single call.
		ID3D11DeviceContext* context = this->gpu_->getContext();
		context->UpdateSubresource(this->uploadY_, 0, nullptr, this->softwareFrame_->data[0], static_cast<UINT>(this->softwareFrame_->linesize[0]), 0);
		context->UpdateSubresource(this->uploadUV_, 0, nullptr, this->softwareFrame_->data[1], static_cast<UINT>(this->softwareFrame_->linesize[1]), 0);
	}

	output.y = this->uploadYView_;
	output.uv = this->uploadUVView_;
	output.width = width;
	output.height = height;
	output.textureWidth = width;
	output.textureHeight = height;
	output.colourMatrix = chooseMatrix(*this->frame_);
	output.transfer = this->frame_->color_trc == AVCOL_TRC_SMPTE2084 ? 1 : 0;
	output.fullRange = fullRange;
	output.tenBit = tenBit;

	const AVStream* stream = this->format_->streams[this->streamIndex_];
	const int64_t timestamp = this->frame_->best_effort_timestamp;
	output.pts = timestamp == AV_NOPTS_VALUE ? 0.0 : static_cast<double>(timestamp) * av_q2d(stream->time_base) - this->firstPts_;
	return true;
}
