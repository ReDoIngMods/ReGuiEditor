#include "BackgroundVideo.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <chrono>
#include <cmath>

namespace {
	using Clock = std::chrono::steady_clock;

	// A picture later than this means the decoder cannot keep up; the clock then catches up instead of playing a burst.
	constexpr double MAX_LATE_SECONDS = 0.5;

	std::string describeError(int code) {
		char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
		av_strerror(code, buffer, sizeof(buffer));
		return buffer;
	}
}

gamegui::BackgroundVideo::~BackgroundVideo() {
	this->close();
}

void gamegui::BackgroundVideo::releaseDecoder() {
	if (this->scaler_) {
		sws_freeContext(this->scaler_);
		this->scaler_ = nullptr;
	}

	if (this->codec_)
		avcodec_free_context(&this->codec_);

	if (this->format_)
		avformat_close_input(&this->format_);

	this->streamIndex_ = -1;
}

bool gamegui::BackgroundVideo::open(const std::string& utf8Path, int maxHeight, std::string& error) {
	this->close();

	int result = avformat_open_input(&this->format_, utf8Path.c_str(), nullptr, nullptr);
	if (result < 0) {
		error = "Could not open the video: " + describeError(result);
		this->releaseDecoder();
		return false;
	}

	if (avformat_find_stream_info(this->format_, nullptr) < 0) {
		error = "Could not read the streams of the video.";
		this->releaseDecoder();
		return false;
	}

	const AVCodec* decoder = nullptr;
	this->streamIndex_ = av_find_best_stream(this->format_, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
	if (this->streamIndex_ < 0 || !decoder) {
		error = "The file has no video stream that can be decoded.";
		this->releaseDecoder();
		return false;
	}

	const AVStream* stream = this->format_->streams[this->streamIndex_];
	this->codec_ = avcodec_alloc_context3(decoder);
	if (!this->codec_ || avcodec_parameters_to_context(this->codec_, stream->codecpar) < 0) {
		error = "Could not set up the decoder.";
		this->releaseDecoder();
		return false;
	}

	this->codec_->thread_count = 0;
	result = avcodec_open2(this->codec_, decoder, nullptr);
	if (result < 0) {
		error = "Could not open the decoder: " + describeError(result);
		this->releaseDecoder();
		return false;
	}

	const int sourceWidth = this->codec_->width;
	const int sourceHeight = this->codec_->height;
	if (sourceWidth <= 0 || sourceHeight <= 0) {
		error = "The video has no size.";
		this->releaseDecoder();
		return false;
	}

	const int limit = std::max(maxHeight, 2);
	this->height_ = std::min(sourceHeight, limit);
	this->width_ = static_cast<int>(std::lround(static_cast<double>(sourceWidth) * this->height_ / sourceHeight));

	// Even sizes keep the scaler's chroma handling simple.
	this->width_ = std::max(2, this->width_ & ~1);
	this->height_ = std::max(2, this->height_ & ~1);

	this->ready_.assign(static_cast<size_t>(this->width_) * this->height_ * 4, 0);
	this->hasNewFrame_ = false;
	this->paused_ = false;

	this->thread_ = std::jthread([this](std::stop_token stop) -> void { this->run(stop); });
	return true;
}

void gamegui::BackgroundVideo::close() {
	if (this->thread_.joinable()) {
		this->thread_.request_stop();
		this->wake_.notify_all();
		this->thread_.join();
	}

	this->releaseDecoder();
	this->width_ = 0;
	this->height_ = 0;
	this->ready_.clear();
	this->hasNewFrame_ = false;
}

void gamegui::BackgroundVideo::setPaused(bool paused) {
	{
		std::lock_guard lock(this->mutex_);
		if (this->paused_ == paused)
			return;

		this->paused_ = paused;
	}

	this->wake_.notify_all();
}

bool gamegui::BackgroundVideo::uploadTo(const rend::Texture2DHandle& texture) {
	if (!texture || !this->hasNewFrame_.exchange(false))
		return false;

	std::lock_guard lock(this->mutex_);
	return texture->writeDataRegion(this->ready_.data(), this->ready_.size(), 0, 0, static_cast<uint32_t>(this->width_), static_cast<uint32_t>(this->height_), static_cast<uint32_t>(this->width_) * 4);
}

bool gamegui::BackgroundVideo::waitUntil(std::stop_token stop, Clock::time_point& base, double seconds) {
	std::unique_lock lock(this->mutex_);

	for (;;) {
		if (stop.stop_requested())
			return false;

		if (this->paused_) {
			// The video stands still while it is paused; its clock moves on by the time it waited.
			const Clock::time_point pausedAt = Clock::now();
			this->wake_.wait(lock, stop, [this]() -> bool { return !this->paused_; });
			if (stop.stop_requested())
				return false;

			base += Clock::now() - pausedAt;
			continue;
		}

		const Clock::time_point due = base + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
		const Clock::time_point now = Clock::now();
		if (now >= due) {
			// Far behind: the clock catches up with the picture.
			if (std::chrono::duration<double>(now - due).count() > MAX_LATE_SECONDS)
				base = now - std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));

			return true;
		}

		this->wake_.wait_until(lock, stop, due, [this]() -> bool { return this->paused_; });
	}
}

void gamegui::BackgroundVideo::convert(const AVFrame& frame, std::vector<uint8_t>& staging) {
	this->scaler_ = sws_getCachedContext(this->scaler_, frame.width, frame.height, static_cast<AVPixelFormat>(frame.format), this->width_, this->height_, AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr);
	if (!this->scaler_)
		return;

	// Pictures of HD size are BT.709 unless the file says otherwise.
	const int matrix = frame.colorspace == AVCOL_SPC_BT470BG || frame.colorspace == AVCOL_SPC_SMPTE170M ? SWS_CS_ITU601 : SWS_CS_ITU709;
	const int* coefficients = sws_getCoefficients(matrix);
	sws_setColorspaceDetails(this->scaler_, coefficients, frame.color_range == AVCOL_RANGE_JPEG ? 1 : 0, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);

	uint8_t* destination[4] = { staging.data(), nullptr, nullptr, nullptr };
	const int destinationStride[4] = { this->width_ * 4, 0, 0, 0 };
	sws_scale(this->scaler_, frame.data, frame.linesize, 0, frame.height, destination, destinationStride);
}

void gamegui::BackgroundVideo::run(std::stop_token stop) {
	AVPacket* packet = av_packet_alloc();
	AVFrame* frame = av_frame_alloc();
	std::vector<uint8_t> staging(static_cast<size_t>(this->width_) * this->height_ * 4);

	const AVStream* stream = this->format_->streams[this->streamIndex_];
	const double timeBase = av_q2d(stream->time_base);

	Clock::time_point base = Clock::now();
	Clock::time_point lastRestart = base;
	double firstSeconds = -1.0;
	bool draining = false;

	// Shows one decoded picture at its time. False when the thread has to stop.
	const auto present = [&]() -> bool {
		double seconds = frame->best_effort_timestamp == AV_NOPTS_VALUE ? 0.0 : static_cast<double>(frame->best_effort_timestamp) * timeBase;
		if (firstSeconds < 0.0) {
			firstSeconds = seconds;
			base = Clock::now();
		}

		if (!this->waitUntil(stop, base, std::max(0.0, seconds - firstSeconds)))
			return false;

		this->convert(*frame, staging);

		{
			std::lock_guard lock(this->mutex_);
			this->ready_ = staging;
		}

		this->hasNewFrame_ = true;
		return true;
	};

	while (!stop.stop_requested()) {
		bool endOfStream = false;

		if (!draining) {
			const int read = av_read_frame(this->format_, packet);
			if (read < 0) {
				draining = true;
				avcodec_send_packet(this->codec_, nullptr);
			} else {
				if (packet->stream_index == this->streamIndex_)
					avcodec_send_packet(this->codec_, packet);

				av_packet_unref(packet);
			}
		}

		for (;;) {
			const int received = avcodec_receive_frame(this->codec_, frame);
			if (received == AVERROR(EAGAIN))
				break;

			if (received < 0) {
				endOfStream = true;
				break;
			}

			const bool keepGoing = present();
			av_frame_unref(frame);
			if (!keepGoing) {
				av_packet_free(&packet);
				av_frame_free(&frame);
				return;
			}
		}

		if (endOfStream) {
			// Loops: back to the start, and the clock starts again with the first picture.
			if (av_seek_frame(this->format_, this->streamIndex_, 0, AVSEEK_FLAG_BACKWARD) < 0) {
				LOG_WARNING(CATEGORY_GUI, "The background video cannot loop: seeking to the start failed.");
				break;
			}

			avcodec_flush_buffers(this->codec_);
			draining = false;
			firstSeconds = -1.0;

			// A still picture or a clip of a few frames would otherwise be decoded over and over as fast as the CPU can.
			const Clock::time_point now = Clock::now();
			if (now - lastRestart < std::chrono::milliseconds(200)) {
				std::unique_lock lock(this->mutex_);
				this->wake_.wait_for(lock, stop, std::chrono::milliseconds(200), []() -> bool { return false; });
			}

			lastRestart = Clock::now();
		}
	}

	av_packet_free(&packet);
	av_frame_free(&frame);
}
