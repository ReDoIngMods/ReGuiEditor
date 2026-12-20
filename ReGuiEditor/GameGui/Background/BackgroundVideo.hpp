#pragma once
#include <Render/Resources/Texture2D.hpp>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <chrono>

struct AVCodecContext;
struct AVFormatContext;
struct AVFrame;
struct SwsContext;

namespace gamegui {
	// Plays a video file in a loop for the background of the canvas. A thread decodes it on the CPU and hands over the newest picture;
	// the GUI uploads it when it draws. There is no sound.
	class BackgroundVideo {
		AVFormatContext* format_ = nullptr;
		AVCodecContext* codec_ = nullptr;
		SwsContext* scaler_ = nullptr;
		int streamIndex_ = -1;

		int width_ = 0;
		int height_ = 0;

		std::jthread thread_;
		std::mutex mutex_;
		std::condition_variable_any wake_;
		bool paused_ = false;

		std::vector<uint8_t> ready_;
		std::atomic<bool> hasNewFrame_ = false;

		void run(std::stop_token stop);

		// Waits until the picture is due; false when the thread has to stop.
		[[nodiscard]] bool waitUntil(std::stop_token stop, std::chrono::steady_clock::time_point& base, double seconds);
		void convert(const AVFrame& frame, std::vector<uint8_t>& staging);
		void releaseDecoder();
	public:
		BackgroundVideo() = default;
		~BackgroundVideo();

		BackgroundVideo(const BackgroundVideo&) = delete;
		BackgroundVideo& operator=(const BackgroundVideo&) = delete;

		// Opens the first video stream and starts decoding. The pictures are scaled down to `maxHeight` rows when taller.
		[[nodiscard]] bool open(const std::string& utf8Path, int maxHeight, std::string& error);
		void close();

		// A paused video holds its picture and carries on from there.
		void setPaused(bool paused);

		[[nodiscard]] int getWidth() const { return this->width_; }
		[[nodiscard]] int getHeight() const { return this->height_; }

		// Whether a picture arrived that was not drawn yet.
		[[nodiscard]] bool hasNewFrame() const { return this->hasNewFrame_.load(); }

		// Writes the newest picture into `texture` (RGBA8, `getWidth()` x `getHeight()`, the top row first) if there is one that was not written yet.
		bool uploadTo(const rend::Texture2DHandle& texture);
	};
}
