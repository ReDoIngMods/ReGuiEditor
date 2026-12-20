#pragma once
#include "GpuContext.hpp"
#include "VideoTypes.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace video {
	// One finished encoding of a frame or sheet.
	struct Candidate {
		std::string family; // "webp", "png" or "jpg"
		std::string extension;
		std::vector<uint8_t> bytes;
		float ssim = 0.0f;
		int quality = 0;
		bool met = false; // ssim >= the target
	};

	// What a family has done so far.
	struct FamilyStats {
		std::atomic<int> wins{ 0 };
		std::atomic<int> quality{ 60 }; // Warm start for the next search.
		std::atomic<float> slope{ 0.0008f }; // SSIM gained per quality point, learned from the searches; it makes the next guess land close.
	};

	// Which families still win; families that never win are skipped for most units to save time.
	struct CandidateStats {
		FamilyStats webp;
		FamilyStats png;
		FamilyStats jpg;
		FamilyStats jxr;
		std::atomic<int> completed{ 0 };

		// Where the time goes (summed over all workers), reported in the log.
		std::atomic<int64_t> encodeNs{ 0 };
		std::atomic<int64_t> measureNs{ 0 };
		std::atomic<int> encodeCalls{ 0 };
		std::atomic<int> measureCalls{ 0 };
		std::atomic<int64_t> measureDecodeNs{ 0 };
		std::atomic<int64_t> measureUploadNs{ 0 };

		[[nodiscard]] FamilyStats& family(const std::string& name) {
			if (name == "webp")
				return this->webp;

			if (name == "png")
				return this->png;

			return name == "jpg" ? this->jpg : this->jxr;
		}
	};

	// The unit (one frame or one sheet) to encode. `rgba` and `reference` hold the same picture.
	struct EncodeJob {
		GpuContext* gpu = nullptr;
		const ConvertSettings* settings = nullptr;
		CandidateStats* stats = nullptr;
		const uint8_t* rgba = nullptr; // Top-down RGBA8, width * height * 4 bytes.
		int width = 0;
		int height = 0;
		const GpuImage* reference = nullptr;
		GpuImage* scratch = nullptr; // A texture of the same size the worker may overwrite.
		int x0 = 0;
		int y0 = 0;
		int x1 = 0;
		int y1 = 0;
		std::vector<std::array<int, 4>> rects; // When not empty, the picture is measured on these rectangles [x0, y0, x1, y1] (the rest of the image is not picture) instead.
		int unitIndex = 0;
	};

	// Number of distinct colours (15-bit RGB), counting stops once it exceeds `limit`.
	[[nodiscard]] int countColors(const uint8_t* rgba, int width, int height, int limit);

	[[nodiscard]] bool encodeWebp(const uint8_t* rgba, int width, int height, bool lossless, int quality, const ConvertSettings& settings, std::vector<uint8_t>& output);
	[[nodiscard]] bool encodePng8(const uint8_t* rgba, int width, int height, std::vector<uint8_t>& output);
	[[nodiscard]] bool encodeJpeg(const uint8_t* rgba, int width, int height, int quality, const ConvertSettings& settings, std::vector<uint8_t>& output);
	[[nodiscard]] bool encodeJxr(const uint8_t* rgba, int width, int height, int quality, std::vector<uint8_t>& output);

	// Decodes an image file the way the game does (FreeImage) into top-down RGBA8.
	[[nodiscard]] bool decodeToRgba(const std::vector<uint8_t>& bytes, int width, int height, std::vector<uint8_t>& output);

	// Tries every enabled family and returns the smallest file that meets the target SSIM
	// (or the highest SSIM when none does).
	[[nodiscard]] bool encodeBest(EncodeJob& job, Candidate& best);
}
