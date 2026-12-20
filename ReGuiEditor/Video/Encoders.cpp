#include "Encoders.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <FreeImage/FreeImage.h>
#include <webp/encode.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>

namespace {
	constexpr int WARMUP_UNITS = 6;
	constexpr int REPROBE_PERIOD = 64;

	struct Memory {
		FIMEMORY* handle = FreeImage_OpenMemory();
		~Memory() { FreeImage_CloseMemory(this->handle); }
	};

	struct Bitmap {
		FIBITMAP* handle = nullptr;
		explicit Bitmap(FIBITMAP* bitmap) : handle(bitmap) {}
		~Bitmap() { if (this->handle) FreeImage_Unload(this->handle); }
		Bitmap(const Bitmap&) = delete;
		Bitmap& operator=(const Bitmap&) = delete;
	};

	bool acquire(FIMEMORY* memory, std::vector<uint8_t>& output) {
		BYTE* data = nullptr;
		DWORD size = 0;
		if (!FreeImage_AcquireMemory(memory, &data, &size))
			return false;

		output.assign(data, data + size);
		return true;
	}

	// RGBA8 (R first in memory, top-down) as a FreeImage 32-bit bitmap (BGRA, bottom-up).
	FIBITMAP* toBitmap(const uint8_t* rgba, int width, int height) {
		FIBITMAP* bitmap = FreeImage_Allocate(width, height, 32);
		if (!bitmap)
			return nullptr;

		for (int y = 0; y < height; ++y) {
			BYTE* row = FreeImage_GetScanLine(bitmap, height - 1 - y);
			const uint8_t* line = rgba + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
			for (int x = 0; x < width; ++x) {
				row[x * 4 + FI_RGBA_RED] = line[x * 4 + 0];
				row[x * 4 + FI_RGBA_GREEN] = line[x * 4 + 1];
				row[x * 4 + FI_RGBA_BLUE] = line[x * 4 + 2];
				row[x * 4 + FI_RGBA_ALPHA] = 255;
			}
		}

		return bitmap;
	}

	// Smallest encoding of the family at or above the target, found by bracketing and interpolating the quality.
	struct Search {
		int qMin;
		int qMax;
		int start;
		int maxSteps;
		float target;
		float tolerance; // A result that meets the target by at most this much is good enough.
		float slope; // SSIM per quality point to expect.
	};

	using EncodeAt = std::function<bool(int quality, std::vector<uint8_t>& bytes)>;
	using Measure = std::function<float(const std::vector<uint8_t>& bytes)>;

	bool searchQuality(const Search& search, const EncodeAt& encode, const Measure& measure, video::Candidate& best, float& slopeOut) {
		int lo = search.qMin - 1; // Highest quality known to fail.
		int hi = search.qMax + 1; // Lowest quality known to pass.
		float loSsim = 0.0f;
		float hiSsim = 1.0f;
		bool anything = false;

		float slope = std::clamp(search.slope, 1e-4f, 0.02f);
		const float aim = search.target + search.tolerance * 0.5f;
		int previousQuality = -1;
		float previousSsim = 0.0f;

		int quality = std::clamp(search.start, search.qMin, search.qMax);
		for (int step = 0; step < std::max(1, search.maxSteps); ++step) {
			std::vector<uint8_t> bytes;
			if (!encode(quality, bytes))
				return anything;

			const float ssim = measure(bytes);
			const bool met = ssim >= search.target;

			const bool better = !anything || (met && (!best.met || bytes.size() < best.bytes.size())) || (!met && !best.met && ssim > best.ssim);
			if (better) {
				best.bytes = std::move(bytes);
				best.ssim = ssim;
				best.quality = quality;
				best.met = met;
			}

			anything = true;
			if (met) {
				hi = quality;
				hiSsim = ssim;
			} else {
				lo = quality;
				loSsim = ssim;
			}

			// Close enough above the target: nothing more to gain.
			if (met && ssim - search.target <= search.tolerance)
				break;

			// The slope between the last two tries is a better guess than the one learned from other units.
			if (previousQuality >= 0 && previousQuality != quality) {
				const float observed = (ssim - previousSsim) / static_cast<float>(quality - previousQuality);
				if (observed > 1e-5f)
					slope = std::clamp(observed, 1e-4f, 0.02f);
			}

			previousQuality = quality;
			previousSsim = ssim;

			int next;
			if (hi <= search.qMax && lo >= search.qMin) {
				if (hi - lo <= 1)
					break;

				const float span = hiSsim - loSsim;
				const float fraction = span > 1e-6f ? (aim - loSsim) / span : 0.5f;
				next = lo + static_cast<int>(std::lround(std::clamp(fraction, 0.05f, 0.95f) * static_cast<float>(hi - lo)));
				next = std::clamp(next, lo + 1, hi - 1);
			} else {
				if (met ? quality <= search.qMin : quality >= search.qMax)
					break;

				int delta = static_cast<int>(std::lround((aim - ssim) / slope));
				if (delta == 0)
					delta = met ? -1 : 1;

				next = std::clamp(quality + std::clamp(delta, -25, 25), search.qMin, search.qMax);
				if (next == quality)
					break;
			}

			quality = next;
		}

		slopeOut = slope;
		return anything;
	}

	WebPPreset webpPresetFor(const std::string& name) {
		if (name == "default")
			return WEBP_PRESET_DEFAULT;

		if (name == "photo")
			return WEBP_PRESET_PHOTO;

		if (name == "drawing")
			return WEBP_PRESET_DRAWING;

		if (name == "icon")
			return WEBP_PRESET_ICON;

		if (name == "text")
			return WEBP_PRESET_TEXT;

		return WEBP_PRESET_PICTURE;
	}
}

int video::countColors(const uint8_t* rgba, int width, int height, int limit) {
	std::vector<uint64_t> seen(32768 / 64, 0);
	int count = 0;
	const size_t pixels = static_cast<size_t>(width) * static_cast<size_t>(height);
	for (size_t index = 0; index < pixels; ++index) {
		const uint8_t* pixel = rgba + index * 4;
		const uint32_t key = (static_cast<uint32_t>(pixel[0] >> 3) << 10) | (static_cast<uint32_t>(pixel[1] >> 3) << 5) | static_cast<uint32_t>(pixel[2] >> 3);
		uint64_t& word = seen[key >> 6];
		const uint64_t bit = 1ull << (key & 63);
		if (!(word & bit)) {
			word |= bit;
			if (++count > limit)
				return count;
		}
	}

	return count;
}

bool video::encodeWebp(const uint8_t* rgba, int width, int height, bool lossless, int quality, const ConvertSettings& settings, std::vector<uint8_t>& output) {
	WebPConfig config;
	if (!WebPConfigPreset(&config, lossless ? WEBP_PRESET_DEFAULT : webpPresetFor(settings.webpPreset), lossless ? 75.0f : static_cast<float>(quality)))
		return false;

	config.lossless = lossless ? 1 : 0;
	config.quality = lossless ? 75.0f : static_cast<float>(quality);
	config.method = std::clamp(settings.webpEffort, 0, 6);
	config.use_sharp_yuv = settings.webpSharpYuv ? 1 : 0;
	config.exact = 0;
	if (!WebPValidateConfig(&config))
		return false;

	WebPPicture picture;
	if (!WebPPictureInit(&picture))
		return false;

	picture.width = width;
	picture.height = height;
	picture.use_argb = lossless ? 1 : 0;
	if (!WebPPictureImportRGBA(&picture, rgba, width * 4)) {
		WebPPictureFree(&picture);
		return false;
	}

	WebPMemoryWriter writer;
	WebPMemoryWriterInit(&writer);
	picture.writer = WebPMemoryWrite;
	picture.custom_ptr = &writer;

	const bool ok = WebPEncode(&config, &picture) != 0;
	if (ok)
		output.assign(writer.mem, writer.mem + writer.size);

	WebPMemoryWriterClear(&writer);
	WebPPictureFree(&picture);
	return ok;
}

bool video::encodePng8(const uint8_t* rgba, int width, int height, std::vector<uint8_t>& output) {
	Bitmap source(toBitmap(rgba, width, height));
	if (!source.handle)
		return false;

	Bitmap rgb(FreeImage_ConvertTo24Bits(source.handle));
	if (!rgb.handle)
		return false;

	// An exact palette when the picture has at most 256 colours; otherwise Wu quantization.
	std::unordered_set<uint32_t> colours;
	bool exact = true;
	const size_t pixels = static_cast<size_t>(width) * static_cast<size_t>(height);
	for (size_t index = 0; index < pixels && exact; ++index) {
		const uint8_t* pixel = rgba + index * 4;
		colours.insert((static_cast<uint32_t>(pixel[0]) << 16) | (static_cast<uint32_t>(pixel[1]) << 8) | pixel[2]);
		exact = colours.size() <= 256;
	}

	Bitmap indexed(nullptr);
	if (exact) {
		indexed.handle = FreeImage_Allocate(width, height, 8);
		if (!indexed.handle)
			return false;

		RGBQUAD* palette = FreeImage_GetPalette(indexed.handle);
		std::unordered_map<uint32_t, uint8_t> lookup;
		for (const uint32_t colour : colours) {
			const uint8_t slot = static_cast<uint8_t>(lookup.size());
			lookup.emplace(colour, slot);
			palette[slot].rgbRed = static_cast<BYTE>(colour >> 16);
			palette[slot].rgbGreen = static_cast<BYTE>(colour >> 8);
			palette[slot].rgbBlue = static_cast<BYTE>(colour);
			palette[slot].rgbReserved = 0;
		}

		for (int y = 0; y < height; ++y) {
			BYTE* row = FreeImage_GetScanLine(indexed.handle, height - 1 - y); // FreeImage rows are bottom-up.
			const uint8_t* line = rgba + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
			for (int x = 0; x < width; ++x)
				row[x] = lookup[(static_cast<uint32_t>(line[x * 4]) << 16) | (static_cast<uint32_t>(line[x * 4 + 1]) << 8) | line[x * 4 + 2]];
		}
	} else {
		indexed.handle = FreeImage_ColorQuantize(rgb.handle, FIQ_WUQUANT);
		if (!indexed.handle)
			return false;
	}

	Memory memory;
	return FreeImage_SaveToMemory(FIF_PNG, indexed.handle, memory.handle, PNG_Z_BEST_COMPRESSION) && acquire(memory.handle, output);
}

bool video::encodeJpeg(const uint8_t* rgba, int width, int height, int quality, const ConvertSettings& settings, std::vector<uint8_t>& output) {
	Bitmap source(toBitmap(rgba, width, height));
	if (!source.handle)
		return false;

	Bitmap rgb(FreeImage_ConvertTo24Bits(source.handle));
	if (!rgb.handle)
		return false;

	const int flags = std::clamp(quality, 1, 100) | JPEG_OPTIMIZE | JPEG_PROGRESSIVE | (settings.jpegSubsampling == "444" ? JPEG_SUBSAMPLING_444 : JPEG_SUBSAMPLING_420);

	Memory memory;
	return FreeImage_SaveToMemory(FIF_JPEG, rgb.handle, memory.handle, flags) && acquire(memory.handle, output);
}

bool video::encodeJxr(const uint8_t* rgba, int width, int height, int quality, std::vector<uint8_t>& output) {
	Bitmap source(toBitmap(rgba, width, height));
	if (!source.handle)
		return false;

	Bitmap rgb(FreeImage_ConvertTo24Bits(source.handle));
	if (!rgb.handle)
		return false;

	// The flags are the quality (1-99) itself; JXR_PROGRESSIVE would only add decoding work.
	Memory memory;
	return FreeImage_SaveToMemory(FIF_JXR, rgb.handle, memory.handle, std::clamp(quality, 1, 99)) && acquire(memory.handle, output);
}

bool video::decodeToRgba(const std::vector<uint8_t>& bytes, int width, int height, std::vector<uint8_t>& output) {
	FIMEMORY* memory = FreeImage_OpenMemory(const_cast<BYTE*>(bytes.data()), static_cast<DWORD>(bytes.size()));
	if (!memory)
		return false;

	const FREE_IMAGE_FORMAT format = FreeImage_GetFileTypeFromMemory(memory, 0);
	Bitmap loaded(format != FIF_UNKNOWN ? FreeImage_LoadFromMemory(format, memory) : nullptr);
	FreeImage_CloseMemory(memory);
	if (!loaded.handle)
		return false;

	Bitmap converted(FreeImage_ConvertTo32Bits(loaded.handle));
	if (!converted.handle || static_cast<int>(FreeImage_GetWidth(converted.handle)) != width || static_cast<int>(FreeImage_GetHeight(converted.handle)) != height)
		return false;

	output.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
	for (int y = 0; y < height; ++y) {
		const BYTE* row = FreeImage_GetScanLine(converted.handle, height - 1 - y);
		uint8_t* line = output.data() + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
		for (int x = 0; x < width; ++x) {
			line[x * 4 + 0] = row[x * 4 + FI_RGBA_RED];
			line[x * 4 + 1] = row[x * 4 + FI_RGBA_GREEN];
			line[x * 4 + 2] = row[x * 4 + FI_RGBA_BLUE];
			line[x * 4 + 3] = 255;
		}
	}

	return true;
}

bool video::encodeBest(EncodeJob& job, Candidate& best) {
	const ConvertSettings& settings = *job.settings;
	CandidateStats& stats = *job.stats;

	// Units finish out of order, so the first few finished units (not the first few started) decide which families are worth trying.
	bool tryAll = stats.completed.load() < WARMUP_UNITS;
	const auto eligible = [&](const std::string& family) -> bool {
		return tryAll || stats.family(family).wins.load() > 0 || job.unitIndex % REPROBE_PERIOD == 0;
	};

	const auto since = [](std::chrono::steady_clock::time_point begin) -> int64_t {
		return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin).count();
	};

	const Measure measure = [&](const std::vector<uint8_t>& bytes) -> float {
		const auto begin = std::chrono::steady_clock::now();
		struct Done { CandidateStats& stats; std::chrono::steady_clock::time_point begin; ~Done() { stats.measureNs += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin).count(); ++stats.measureCalls; } } done{ stats, begin };
		std::vector<uint8_t> decoded;
		const auto decodeBegin = std::chrono::steady_clock::now();
		if (!decodeToRgba(bytes, job.width, job.height, decoded))
			return 0.0f;

		stats.measureDecodeNs += since(decodeBegin);
		const auto uploadBegin = std::chrono::steady_clock::now();
		job.gpu->upload(*job.scratch, decoded.data(), job.width, job.height);
		stats.measureUploadNs += since(uploadBegin);
		if (job.rects.empty())
			return job.gpu->ssim(*job.reference, *job.scratch, job.x0, job.y0, job.x1, job.y1);

		return job.gpu->ssimRects(*job.reference, *job.scratch, job.rects);
	};

	std::vector<Candidate> candidates;
	const auto consider = [&](Candidate candidate) -> void {
		candidates.push_back(std::move(candidate));
	};

	for (int pass = 0; pass < 2 && candidates.empty(); ++pass) {
		tryAll = tryAll || pass == 1;
		const int colours = (settings.webpLossless || settings.png8) ? countColors(job.rgba, job.width, job.height, settings.losslessMaxColors) : INT32_MAX;
		const bool fewColours = colours <= settings.losslessMaxColors;

		if (settings.webpLossy && eligible("webp")) {
			Candidate candidate;
			candidate.family = "webp";
			candidate.extension = "webp";
			const Search search = { settings.webpQualityMin, settings.webpQualityMax, stats.webp.quality.load(), settings.maxSearchSteps, static_cast<float>(settings.targetSsim), static_cast<float>(settings.ssimTolerance), stats.webp.slope.load() };
			const EncodeAt encode = [&](int quality, std::vector<uint8_t>& bytes) -> bool {
				const auto begin = std::chrono::steady_clock::now();
				const bool ok = encodeWebp(job.rgba, job.width, job.height, false, quality, settings, bytes);
				stats.encodeNs += since(begin);
				++stats.encodeCalls;
				return ok;
			};
			float slope = 0.0f;
			if (searchQuality(search, encode, measure, candidate, slope)) {
				stats.webp.quality = candidate.quality;
				stats.webp.slope = 0.6f * stats.webp.slope.load() + 0.4f * slope;
				consider(std::move(candidate));
			}
		}

		if (settings.webpLossless && fewColours && eligible("webp")) {
			Candidate candidate;
			candidate.family = "webp";
			candidate.extension = "webp";
			if (encodeWebp(job.rgba, job.width, job.height, true, 75, settings, candidate.bytes)) {
				candidate.ssim = 1.0f;
				candidate.met = true;
				consider(std::move(candidate));
			}
		}

		if (settings.png8 && fewColours && eligible("png")) {
			Candidate candidate;
			candidate.family = "png";
			candidate.extension = "png";
			if (encodePng8(job.rgba, job.width, job.height, candidate.bytes)) {
				candidate.ssim = measure(candidate.bytes);
				candidate.met = candidate.ssim >= static_cast<float>(settings.targetSsim);
				consider(std::move(candidate));
			}
		}

		if (settings.jpeg && eligible("jpg")) {
			Candidate candidate;
			candidate.family = "jpg";
			candidate.extension = "jpg";
			const Search search = { settings.jpegQualityMin, settings.jpegQualityMax, stats.jpg.quality.load(), settings.maxSearchSteps, static_cast<float>(settings.targetSsim), static_cast<float>(settings.ssimTolerance), stats.jpg.slope.load() };
			const EncodeAt encode = [&](int quality, std::vector<uint8_t>& bytes) -> bool {
				const auto begin = std::chrono::steady_clock::now();
				const bool ok = encodeJpeg(job.rgba, job.width, job.height, quality, settings, bytes);
				stats.encodeNs += since(begin);
				++stats.encodeCalls;
				return ok;
			};
			float slope = 0.0f;
			if (searchQuality(search, encode, measure, candidate, slope)) {
				stats.jpg.quality = candidate.quality;
				stats.jpg.slope = 0.6f * stats.jpg.slope.load() + 0.4f * slope;
				consider(std::move(candidate));
			}
		}

		if (settings.jxr && eligible("jxr")) {
			Candidate candidate;
			candidate.family = "jxr";
			candidate.extension = "jxr";
			const Search search = { 10, 95, stats.jxr.quality.load(), settings.maxSearchSteps, static_cast<float>(settings.targetSsim), static_cast<float>(settings.ssimTolerance), stats.jxr.slope.load() };
			const EncodeAt encode = [&](int quality, std::vector<uint8_t>& bytes) -> bool {
				const auto begin = std::chrono::steady_clock::now();
				const bool ok = encodeJxr(job.rgba, job.width, job.height, quality, bytes);
				stats.encodeNs += since(begin);
				++stats.encodeCalls;
				return ok;
			};
			float slope = 0.0f;
			if (searchQuality(search, encode, measure, candidate, slope)) {
				stats.jxr.quality = candidate.quality;
				stats.jxr.slope = 0.6f * stats.jxr.slope.load() + 0.4f * slope;
				consider(std::move(candidate));
			}
		}
	}

	if (candidates.empty()) {
		LOG_ERROR(CATEGORY_VIDEO, "No encoder produced a result for unit {}.", job.unitIndex);
		return false;
	}

	const auto rank = [](const Candidate& candidate) -> int {
		return candidate.family == "webp" ? 0 : (candidate.family == "png" ? 1 : (candidate.family == "jxr" ? 2 : 3));
	};

	size_t bestIndex = 0;
	for (size_t index = 1; index < candidates.size(); ++index) {
		const Candidate& current = candidates[bestIndex];
		const Candidate& other = candidates[index];

		bool replace;
		if (other.met != current.met)
			replace = other.met;
		else if (other.met)
			replace = other.bytes.size() < current.bytes.size() || (other.bytes.size() == current.bytes.size() && rank(other) < rank(current));
		else
			replace = other.ssim > current.ssim;

		if (replace)
			bestIndex = index;
	}

	best = std::move(candidates[bestIndex]);
	++stats.family(best.family).wins;
	++stats.completed;
	return true;
}
