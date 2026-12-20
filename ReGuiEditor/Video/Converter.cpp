#include "Converter.hpp"

#include "AudioStage.hpp"
#include "Decoder.hpp"
#include "Encoders.hpp"
#include "GpuContext.hpp"

#include <Base/Json/JSONValue.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <format>
#include <functional>
#include <future>
#include <queue>
#include <optional>
#include <regex>

namespace {
	// A fixed number of threads taking jobs from a bounded queue (the producer waits when it is full, which bounds memory).
	class WorkerPool {
		std::vector<std::thread> threads_;
		std::queue<std::function<void()>> queue_;
		std::mutex mutex_;
		std::condition_variable wake_;
		std::condition_variable space_;
		size_t capacity_;
		size_t active_ = 0;
		bool stopping_ = false;
	public:
		WorkerPool(int threads, size_t capacity) : capacity_(capacity) {
			for (int index = 0; index < threads; ++index) {
				this->threads_.emplace_back([this]() -> void {
					while (true) {
						std::function<void()> job;
						{
							std::unique_lock lock(this->mutex_);
							this->wake_.wait(lock, [this]() -> bool { return this->stopping_ || !this->queue_.empty(); });
							if (this->queue_.empty())
								return;

							job = std::move(this->queue_.front());
							this->queue_.pop();
							++this->active_;
						}

						job();

						{
							std::lock_guard lock(this->mutex_);
							--this->active_;
						}

						this->space_.notify_all();
					}
				});
			}
		}

		~WorkerPool() { this->finish(); }

		void submit(std::function<void()> job) {
			std::unique_lock lock(this->mutex_);
			this->space_.wait(lock, [this]() -> bool { return this->queue_.size() + this->active_ < this->capacity_; });
			this->queue_.push(std::move(job));
			this->wake_.notify_one();
		}

		void finish() {
			{
				std::lock_guard lock(this->mutex_);
				this->stopping_ = true;
			}

			this->wake_.notify_all();
			for (std::thread& thread : this->threads_) {
				if (thread.joinable())
					thread.join();
			}

			this->threads_.clear();
		}
	};

	struct UnitOutput {
		std::string file;
		std::string family;
		float ssim = 1.0f;
		bool met = true;
		int64_t bytes = 0;
		bool ok = false;
	};

	// Pixels of repeated picture edge around every tile of a sheet. Filtering at the edge of a tile reads the pixels next to it; those are
	// the tile's own edge instead of a neighbouring picture, so the border of the video does not flicker.
	constexpr int TILE_GUTTER = 2;

	// Fills the gutter around the tile at (x, y) of size width x height with the nearest pixel of the tile. Only the gutter is written.
	void fillRectGutters(std::vector<uint8_t>& rgba, int sheetWidth, int x, int y, int width, int height, int gutter) {
		const auto pixel = [&](int px, int py) -> uint8_t* { return rgba.data() + (static_cast<size_t>(py) * static_cast<size_t>(sheetWidth) + static_cast<size_t>(px)) * 4; };

		for (int row = 0; row < height; ++row) {
			const uint8_t* first = pixel(x, y + row);
			const uint8_t* last = pixel(x + width - 1, y + row);
			for (int step = 1; step <= gutter; ++step) {
				std::memcpy(pixel(x - step, y + row), first, 4);
				std::memcpy(pixel(x + width - 1 + step, y + row), last, 4);
			}
		}

		const size_t rowBytes = static_cast<size_t>(width + 2 * gutter) * 4;
		for (int step = 1; step <= gutter; ++step) {
			std::memcpy(pixel(x - gutter, y - step), pixel(x - gutter, y), rowBytes);
			std::memcpy(pixel(x - gutter, y + height - 1 + step), pixel(x - gutter, y + height - 1), rowBytes);
		}
	}

	// A sheet of cells of P-frames being filled: the cells sit in a grid of square tiles.
	struct CellSheet {
		std::shared_ptr<video::GpuImage> image;
		int columns = 0;
		int rows = 0; // Room.
		int count = 0;
		std::vector<std::array<int, 4>> rects; // [x0, y0, x1, y1] of each tile's picture, without gutter.
		std::vector<std::array<int, 2>> owners; // Unique frame of each tile, and the index in its `cells` where the sheet number goes.
	};

	int roundEven(double value) {
		return std::max(2, static_cast<int>(std::lround(value / 2.0)) * 2);
	}
}

video::Converter::~Converter() {
	this->cancel_ = true;
	if (this->thread_.joinable())
		this->thread_.join();
}

void video::Converter::update(const std::function<void(ConvertProgress&)>& change) {
	std::lock_guard lock(this->mutex_);
	change(this->progress_);
}

video::ConvertProgress video::Converter::getProgress() const {
	std::lock_guard lock(this->mutex_);
	return this->progress_;
}

bool video::Converter::isRunning() const {
	std::lock_guard lock(this->mutex_);
	return this->progress_.state == "running";
}

void video::Converter::cancel() {
	this->cancel_ = true;
}

bool video::Converter::start(const ConvertSettings& settings, std::string& error) {
	if (this->isRunning()) {
		error = "A conversion is already running";
		return false;
	}

	if (settings.inputPath.empty() || !std::filesystem::exists(std::filesystem::path(reinterpret_cast<const char8_t*>(settings.inputPath.c_str())))) {
		error = "Could not open " + settings.inputPath;
		return false;
	}

	if (settings.outputDir.empty()) {
		error = "No output folder";
		return false;
	}

	if (platform::FileSystem::isGameDirectory(settings.outputDir)) {
		error = "The output folder is inside the game's files, which the editor never writes";
		return false;
	}

	const auto resolved = this->fileSystem_.resolve(settings.outputDir);
	if (!resolved) {
		error = "The output folder is not a known path: " + settings.outputDir;
		return false;
	}

	if (settings.targetSsim <= 0.0 || settings.targetSsim > 1.0 || settings.mergeSsim <= 0.0 || settings.mergeSsim > 1.0 || settings.holdSsim <= 0.0 || settings.holdSsim > 1.0) {
		error = "The SSIM targets must be between 0 and 1";
		return false;
	}

	if (settings.framesPerSheet < 1 || settings.maxHeight < 2 || settings.fps <= 0.0) {
		error = "Invalid picture settings";
		return false;
	}

	if (this->thread_.joinable())
		this->thread_.join();

	this->cancel_ = false;
	this->update([](ConvertProgress& progress) -> void { progress = ConvertProgress{}; progress.state = "running"; progress.stage = "Starting"; });
	this->thread_ = std::thread([this, settings]() -> void { this->run(settings); });
	return true;
}

void video::Converter::run(ConvertSettings settings) {
	const auto begin = std::chrono::steady_clock::now();
	const auto fail = [this](const std::string& message) -> void {
		LOG_ERROR(CATEGORY_VIDEO, "Conversion failed: {}", message);
		this->update([&](ConvertProgress& progress) -> void { progress.state = "error"; progress.error = message; });
	};

	const std::filesystem::path outputReal = this->fileSystem_.resolve(settings.outputDir).value_or(std::filesystem::path());
	// Removes the files a conversion writes (never anything else in the folder), and the folder when that leaves it empty.
	const auto clearGenerated = [&](bool removeFolder) -> void {
		static const std::regex generated("s[0-9]{4}\\.(webp|png|jpg|jxr)|video\\.json|audio\\.wav", std::regex::icase);
		std::error_code ignored;
		if (!std::filesystem::is_directory(outputReal, ignored))
			return;

		for (const auto& entry : std::filesystem::directory_iterator(outputReal, ignored)) {
			if (entry.is_regular_file() && std::regex_match(entry.path().filename().string(), generated))
				std::filesystem::remove(entry.path(), ignored);
		}

		if (removeFolder && std::filesystem::is_empty(outputReal, ignored))
			std::filesystem::remove(outputReal, ignored);
	};
	const auto discardOutput = [&]() -> void { clearGenerated(true); };

	std::string error;
	std::unique_ptr<GpuContext> gpu = GpuContext::create(this->fileSystem_, this->cache_, error);
	if (!gpu) {
		fail(error);
		return;
	}

	Decoder decoder;
	if (!decoder.open(settings.inputPath, *gpu, settings.forceSoftwareDecode, error)) {
		fail(error);
		return;
	}

	// Output size.
	const int sourceWidth = decoder.getWidth();
	const int sourceHeight = decoder.getHeight();
	double scale = 1.0;
	if (sourceHeight > settings.maxHeight)
		scale = static_cast<double>(settings.maxHeight) / sourceHeight;

	if (settings.maxWidth > 0 && sourceWidth * scale > settings.maxWidth)
		scale = static_cast<double>(settings.maxWidth) / sourceWidth;

	const int width = roundEven(sourceWidth * scale);
	const int height = roundEven(sourceHeight * scale);

	// Timing.
	const double sourceFps = decoder.getSourceFps();
	const double fps = sourceFps > 0.0 ? std::min(settings.fps, sourceFps) : settings.fps;
	const double mediaDuration = decoder.getDuration();
	const double start = std::max(0.0, settings.startSeconds);
	const double end = settings.endSeconds > start ? settings.endSeconds : mediaDuration;
	const double span = end - start;
	if (span <= 0.0) {
		fail("The selected range is empty");
		return;
	}

	const int totalTicks = std::max(1, static_cast<int>(std::lround(span * fps)));
	const double tolerance = 0.5 / (sourceFps > 0.0 ? sourceFps : fps);

	// Sheet capacity.
	const int sheetLimit = std::clamp(settings.maxSheetSize, 1, MAX_SHEET_SIZE);
	int capacity = 1;
	for (int count = settings.framesPerSheet; count > 1; --count) {
		const int columns = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
		const int rows = (count + columns - 1) / columns;
		if (columns * (width + 2 * TILE_GUTTER) <= sheetLimit && rows * (height + 2 * TILE_GUTTER) <= sheetLimit) {
			capacity = count;
			break;
		}
	}

	if (width > 8192 || height > 8192) {
		fail("Frame size too large for a sheet");
		return;
	}

	this->update([&](ConvertProgress& progress) -> void { progress.stage = "Converting"; progress.framesTotal = totalTicks; });

	// Clear what an earlier conversion left in the folder.
	clearGenerated(false);

	// The soundtrack is made alongside the pictures.
	std::future<AudioStageOutput> audioFuture = std::async(std::launch::async, [this, &settings]() -> AudioStageOutput { return runAudioStage(this->fileSystem_, settings); });
	const auto discardAudio = [&]() -> void {
		const AudioStageOutput stage = audioFuture.get();
		std::error_code ignored;
		for (const std::string& path : { stage.result.bankPath, stage.result.bankPath.empty() ? std::string() : stage.result.bankPath.substr(0, stage.result.bankPath.size() - 5) + ".strings.bank" }) {
			if (const auto real = path.empty() ? std::nullopt : this->fileSystem_.resolve(path))
				std::filesystem::remove(*real, ignored);
		}
	};

	const int threads = settings.threads > 0 ? settings.threads : static_cast<int>(std::max(2u, std::thread::hardware_concurrency()) - 1);
	CandidateStats stats;
	std::mutex resultMutex;
	std::vector<UnitOutput> outputs;
	std::vector<SheetInfo> sheets;
	std::atomic<int64_t> bytesWritten{ 0 };
	std::atomic<bool> encodeFailed{ false };

	WorkerPool pool(threads, static_cast<size_t>(threads) * 2);

	// What the converter keeps for each unique frame until the sheets are written.
	struct FrameRecord {
		int sheet = -1; // I-frame: where its picture ended up.
		int tile = 0;
		int key = -1; // P-frame: the unique index of the I-frame it follows; -1 for an I-frame.
		std::vector<int> cells; // P-frame: cell, sheet, tile for each cell that changed since the frame before.
	};

	std::vector<FrameRecord> frames;
	std::vector<std::shared_ptr<GpuImage>> pendingKeys; // Full frames waiting for their sheet.
	std::vector<int> pendingKeyFrames;
	int keyUnique = -1; // The I-frame that P-frames follow.
	int framesSinceKey = 0;
	CellSheet cellSheet;
	int uniqueCount = 0;
	int sheetCount = 0;
	int keyFrameCount = 0;
	int patchFrameCount = 0;
	int64_t vramBytes = 0;
	std::vector<std::vector<int>> timeline;

	const int gutterWidth = width + 2 * TILE_GUTTER;
	const int gutterHeight = height + 2 * TILE_GUTTER;

	// The cells of P-frames.
	const int block = std::max(16, (settings.diffBlock + 15) / 16 * 16);
	const int cellPitch = block + 2 * TILE_GUTTER;
	const int cellsX = (width + block - 1) / block;
	const int cellsY = (height + block - 1) / block;
	const int cellCount = cellsX * cellsY;
	const int detectPerCell = block / DIFF_BLOCK;
	std::vector<char> dirty(static_cast<size_t>(cellCount), 0); // Cells that differ from the I-frame at this frame.
	DiffGrid grid;
	int candidateCount = 0; // P-frame candidates seen, with the sums of how much of the picture they change.
	double candidateChangedSum = 0.0;
	double candidateDirtySum = 0.0;
	double candidateCostSum = 0.0;

	// Time the producer thread spends in each stage (seconds), to see what to optimize.
	double decodeSeconds = 0.0;
	double convertSeconds = 0.0;
	double mergeSeconds = 0.0;
	double diffSeconds = 0.0;
	double flushSeconds = 0.0;
	const auto seconds = [](std::chrono::steady_clock::time_point since) -> double {
		return std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count();
	};

	// Reads a finished sheet back, adds the gutters, and encodes it on the pool. `rects` are the tiles to measure ([x0, y0, x1, y1]); empty measures the whole sheet.
	const auto submitSheet = [&](std::shared_ptr<GpuImage> sheet, int sheetWidth, int sheetHeight, int unitIndex, std::vector<std::array<int, 4>> tiles, int gutter) -> void {
		pool.submit([&, sheet, sheetWidth, sheetHeight, unitIndex, tiles = std::move(tiles), gutter]() -> void {
			if (this->cancel_ || encodeFailed)
				return;

			std::vector<uint8_t> rgba;
			if (!gpu->readback(*sheet, 0, 0, sheetWidth, sheetHeight, rgba)) {
				encodeFailed = true;
				return;
			}

			if (gutter > 0) {
				for (const std::array<int, 4>& tile : tiles)
					fillRectGutters(rgba, sheetWidth, tile[0], tile[1], tile[2] - tile[0], tile[3] - tile[1], gutter);

				// The picture the encodings are measured against has the gutters too.
				gpu->upload(*sheet, rgba.data(), sheetWidth, sheetHeight);
			}

			GpuImage scratch = gpu->createImage(sheetWidth, sheetHeight, false);
			EncodeJob job;
			job.gpu = gpu.get();
			job.settings = &settings;
			job.stats = &stats;
			job.rgba = rgba.data();
			job.width = sheetWidth;
			job.height = sheetHeight;
			job.reference = sheet.get();
			job.scratch = &scratch;
			job.x1 = sheetWidth;
			job.y1 = sheetHeight;
			job.rects = tiles;
			job.unitIndex = unitIndex;

			Candidate best;
			if (!encodeBest(job, best)) {
				encodeFailed = true;
				return;
			}

			const std::string file = std::format("s{:04d}.{}", unitIndex, best.extension);
			if (!this->fileSystem_.writeFile(std::filesystem::path(settings.outputDir) / file, best.bytes.data(), best.bytes.size())) {
				encodeFailed = true;
				return;
			}

			bytesWritten += static_cast<int64_t>(best.bytes.size());
			std::lock_guard lock(resultMutex);
			UnitOutput& output = outputs[static_cast<size_t>(unitIndex)];
			output.file = file;
			output.family = best.family;
			output.ssim = best.ssim;
			output.met = best.met;
			output.bytes = static_cast<int64_t>(best.bytes.size());
			output.ok = true;
			sheets[static_cast<size_t>(unitIndex)].file = file;
		});
	};

	// Full frames: a grid of tiles, each with a gutter.
	const auto flushKeys = [&]() -> void {
		if (pendingKeys.empty())
			return;

		const auto flushBegin = std::chrono::steady_clock::now();
		const int count = static_cast<int>(pendingKeys.size());
		const int columns = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
		const int rows = (count + columns - 1) / columns;
		const int gutter = count > 1 ? TILE_GUTTER : 0;
		const int tileWidth = width + 2 * gutter;
		const int tileHeight = height + 2 * gutter;
		const int sheetWidth = columns * tileWidth;
		const int sheetHeight = rows * tileHeight;
		const int unitIndex = sheetCount++;

		auto sheet = std::make_shared<GpuImage>(gpu->createImage(sheetWidth, sheetHeight, false));
		std::vector<std::array<int, 4>> tiles;
		for (int tile = 0; tile < count; ++tile) {
			const int x = (tile % columns) * tileWidth + gutter;
			const int y = (tile / columns) * tileHeight + gutter;
			gpu->copyRegion(*sheet, x, y, *pendingKeys[static_cast<size_t>(tile)]);
			tiles.push_back({ x, y, x + width, y + height });
			FrameRecord& record = frames[static_cast<size_t>(pendingKeyFrames[static_cast<size_t>(tile)])];
			record.sheet = unitIndex;
			record.tile = tile;
		}

		SheetInfo info;
		info.kind = "key";
		info.columns = columns;
		info.rows = rows;
		info.count = count;
		info.gutter = gutter;
		pendingKeys.clear();
		pendingKeyFrames.clear();
		vramBytes += static_cast<int64_t>(sheetWidth) * sheetHeight * 4;

		{
			std::lock_guard lock(resultMutex);
			sheets.push_back(info);
			outputs.emplace_back();
		}

		submitSheet(sheet, sheetWidth, sheetHeight, unitIndex, std::move(tiles), gutter);
		flushSeconds += seconds(flushBegin);
	};

	// P-frames: the cells in a grid of tiles of one sheet.
	const auto flushCells = [&]() -> void {
		if (!cellSheet.image || cellSheet.count == 0) {
			cellSheet = CellSheet{};
			return;
		}

		const auto flushBegin = std::chrono::steady_clock::now();
		const int unitIndex = sheetCount++;
		const int usedRows = (cellSheet.count + cellSheet.columns - 1) / cellSheet.columns;

		SheetInfo info;
		info.kind = "cells";
		info.columns = cellSheet.columns;
		info.rows = usedRows;
		info.count = cellSheet.count;
		info.gutter = TILE_GUTTER;
		std::vector<std::array<int, 4>> tiles = cellSheet.rects;
		for (const std::array<int, 2>& owner : cellSheet.owners)
			frames[static_cast<size_t>(owner[0])].cells[static_cast<size_t>(owner[1])] = unitIndex;

		vramBytes += static_cast<int64_t>(cellSheet.columns) * cellPitch * usedRows * cellPitch * 4;

		{
			std::lock_guard lock(resultMutex);
			sheets.push_back(info);
			outputs.emplace_back();
		}

		submitSheet(cellSheet.image, cellSheet.columns * cellPitch, usedRows * cellPitch, unitIndex, std::move(tiles), TILE_GUTTER);
		cellSheet = CellSheet{};
		flushSeconds += seconds(flushBegin);
	};

	GpuImage latest = gpu->createImage(width, height, true);
	GpuImage canvas = gpu->createImage(width, height, false); // What the viewer has on screen at this frame, as far as the converter keeps it up to date.

	// Sheets for cells are about as big as sheets for full frames.
	const int sheetTiles = std::max(1, sheetLimit / cellPitch);
	const int cellsPerSheet = std::max(4, capacity * gutterWidth * gutterHeight / (cellPitch * cellPitch));
	const int sheetColumns = std::min(sheetTiles, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(cellsPerSheet)))));
	const int sheetRows = std::min(sheetTiles, (cellsPerSheet + sheetColumns - 1) / sheetColumns);

	// Puts the cell at (cellX, cellY) of the latest picture into the next tile of the sheet and notes it in the P-frame.
	const auto addCell = [&](int unique, int cellX, int cellY) -> void {
		if (cellSheet.image && cellSheet.count >= cellSheet.columns * cellSheet.rows)
			flushCells();

		if (!cellSheet.image) {
			cellSheet = CellSheet{};
			cellSheet.columns = sheetColumns;
			cellSheet.rows = sheetRows;
			cellSheet.image = std::make_shared<GpuImage>(gpu->createImage(sheetColumns * cellPitch, sheetRows * cellPitch, false));
		}

		const int pixelX = cellX * block;
		const int pixelY = cellY * block;
		const int cellWidth = std::min(block, width - pixelX);
		const int cellHeight = std::min(block, height - pixelY);
		const int tile = cellSheet.count++;
		const int x = (tile % cellSheet.columns) * cellPitch + TILE_GUTTER;
		const int y = (tile / cellSheet.columns) * cellPitch + TILE_GUTTER;
		gpu->copyBox(*cellSheet.image, x, y, latest, pixelX, pixelY, cellWidth, cellHeight);
		gpu->copyBox(canvas, pixelX, pixelY, latest, pixelX, pixelY, cellWidth, cellHeight);
		cellSheet.rects.push_back({ x, y, x + cellWidth, y + cellHeight });

		FrameRecord& record = frames[static_cast<size_t>(unique)];
		record.cells.push_back(cellY * cellsX + cellX);
		cellSheet.owners.push_back({ unique, static_cast<int>(record.cells.size()) });
		record.cells.push_back(-1);
		record.cells.push_back(tile);
	};

	// Decode, scale, merge near-duplicates and build sheets.
	GpuImage mergeReference = gpu->createImage(width, height, false);
	bool haveReference = false;
	bool haveLatest = false;
	int tick = 0;
	int ticksDone = 0;

	const auto tickTime = [&](int index) -> double { return start + static_cast<double>(index) / fps; };

	const auto serveTick = [&]() -> void {
		bool keep = false;
		if (!haveReference) {
			keep = true;
		} else {
			const auto mergeBegin = std::chrono::steady_clock::now();
			const float similarity = gpu->ssim(mergeReference, latest, 0, 0, width, height);
			mergeSeconds += seconds(mergeBegin);
			const bool still = similarity >= static_cast<float>(settings.holdSsim);
			const bool nearly = similarity >= static_cast<float>(settings.mergeSsim) && (settings.maxHoldTicks <= 0 || timeline.back()[1] < settings.maxHoldTicks);
			keep = !still && !nearly;
		}

		if (keep) {
			const int unique = uniqueCount++;
			frames.emplace_back();

			// A frame is a P-frame when little of the picture changed, in few places.
			std::vector<int> changedCells;
			bool asPatch = false;
			if (settings.diffFrames && keyUnique >= 0 && framesSinceKey < settings.keyInterval) {
				const auto diffBegin = std::chrono::steady_clock::now();
				const bool measured = gpu->diffGrid(canvas, latest, static_cast<float>(std::clamp(settings.diffThreshold, 0, 255)) / 255.0f, grid);
				diffSeconds += seconds(diffBegin);
				if (measured) {
					double activityTotal = 0.0;
					double activityChanged = 0.0;
					int dirtyAfter = static_cast<int>(std::count(dirty.begin(), dirty.end(), 1));
					for (int cellY = 0; cellY < cellsY; ++cellY) {
						for (int cellX = 0; cellX < cellsX; ++cellX) {
							bool changed = false;
							double activity = 0.0;
							for (int blockY = cellY * detectPerCell; blockY < std::min((cellY + 1) * detectPerCell, grid.blocksY); ++blockY) {
								for (int blockX = cellX * detectPerCell; blockX < std::min((cellX + 1) * detectPerCell, grid.blocksX); ++blockX) {
									const size_t index = static_cast<size_t>(blockY) * grid.blocksX + blockX;
									changed = changed || grid.changed[index] != 0;
									activity += grid.activity[index];
								}
							}

							activityTotal += activity;
							if (changed) {
								const int cell = cellY * cellsX + cellX;
								changedCells.push_back(cell);
								activityChanged += activity;
								if (!dirty[static_cast<size_t>(cell)])
									++dirtyAfter;
							}
						}
					}

					++candidateCount;
					candidateChangedSum += static_cast<double>(changedCells.size()) / cellCount;
					candidateDirtySum += static_cast<double>(dirtyAfter) / cellCount;
					candidateCostSum += activityTotal > 0.0 ? activityChanged / activityTotal : 0.0;
					asPatch = dirtyAfter <= settings.diffMaxArea * cellCount && activityChanged <= settings.diffMaxCost * activityTotal;
				}
			}

			FrameRecord& record = frames[static_cast<size_t>(unique)];
			if (asPatch) {
				record.key = keyUnique;
				for (const int cell : changedCells) {
					dirty[static_cast<size_t>(cell)] = 1;
					addCell(unique, cell % cellsX, cell / cellsX);
				}

				++framesSinceKey;
				++patchFrameCount;
			} else {
				auto copy = std::make_shared<GpuImage>(gpu->createImage(width, height, false));
				gpu->copyRegion(*copy, 0, 0, latest);
				gpu->copyRegion(canvas, 0, 0, latest);
				std::fill(dirty.begin(), dirty.end(), 0);
				keyUnique = unique;
				framesSinceKey = 0;
				pendingKeys.push_back(copy);
				pendingKeyFrames.push_back(unique);
				++keyFrameCount;
				if (static_cast<int>(pendingKeys.size()) >= capacity)
					flushKeys();
			}

			gpu->copyRegion(mergeReference, 0, 0, latest);
			haveReference = true;
			timeline.push_back({ unique, 1 });
		} else {
			++timeline.back()[1];
		}

		++tick;
		++ticksDone;
	};

	decoder.seek(start);
	YuvFrame frame;
	while (tick < totalTicks && !this->cancel_ && !encodeFailed) {
		const auto decodeBegin = std::chrono::steady_clock::now();
		const bool gotFrame = decoder.next(frame);
		decodeSeconds += seconds(decodeBegin);
		if (!gotFrame)
			break;

		if (frame.pts < start - tolerance)
			continue;

		bool converted = false;
		const auto convertBegin = std::chrono::steady_clock::now();
		if (!haveLatest) {
			gpu->convert(frame, latest);
			haveLatest = true;
			converted = true;
		}

		while (tick < totalTicks && tickTime(tick) + tolerance < frame.pts)
			serveTick();

		if (tick < totalTicks && !converted)
			gpu->convert(frame, latest);

		convertSeconds += seconds(convertBegin);

		const int done = ticksDone;
		const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
		this->update([&](ConvertProgress& progress) -> void {
			progress.framesDone = done;
			progress.uniqueFrames = uniqueCount;
			progress.bytesWritten = bytesWritten;
			progress.etaSeconds = done > 0 ? elapsed / done * (totalTicks - done) : 0.0;
		});
	}

	// What is left of the timeline is the last decoded frame, held.
	if (!this->cancel_ && !encodeFailed && haveLatest) {
		while (tick < totalTicks)
			serveTick();
	}

	flushKeys();
	flushCells();
	const double producerSeconds = seconds(begin);
	this->update([](ConvertProgress& progress) -> void { progress.stage = "Encoding"; });
	pool.finish();
	LOG_INFO(CATEGORY_VIDEO, "Timing: producer {:.1f}s (decode {:.1f}, convert+serve {:.1f}, merge-ssim {:.1f}, diff {:.1f}, sheets {:.1f}); pool done at {:.1f}s; encode {:.1f}s cpu over {} calls, measure {:.1f}s cpu over {} calls (decode {:.1f}, upload {:.1f})",
		producerSeconds, decodeSeconds, convertSeconds, mergeSeconds, diffSeconds, flushSeconds, seconds(begin), stats.encodeNs.load() / 1e9, stats.encodeCalls.load(), stats.measureNs.load() / 1e9, stats.measureCalls.load(), stats.measureDecodeNs.load() / 1e9, stats.measureUploadNs.load() / 1e9);

	if (candidateCount > 0)
		LOG_INFO(CATEGORY_VIDEO, "P-frame candidates: {}; on average {:.0f}% of the cells changed since the frame before, {:.0f}% since the I-frame, holding {:.0f}% of the detail", candidateCount, 100.0 * candidateChangedSum / candidateCount, 100.0 * candidateDirtySum / candidateCount, 100.0 * candidateCostSum / candidateCount);

	if (this->cancel_) {
		discardAudio();
		discardOutput();
		this->update([](ConvertProgress& progress) -> void { progress.state = "cancelled"; });
		return;
	}

	if (!haveLatest) {
		discardAudio();
		discardOutput();
		fail("The file has no decodable video frames");
		return;
	}

	if (encodeFailed) {
		discardAudio();
		discardOutput();
		fail("Encoding failed; see the output log");
		return;
	}

	// Result and manifest.
	ConvertResult result;
	result.width = width;
	result.height = height;
	result.frames = totalTicks;
	result.uniqueFrames = uniqueCount;
	result.sheets = static_cast<int>(sheets.size());
	result.keyFrames = keyFrameCount;
	result.patchFrames = patchFrameCount;
	result.hardwareDecode = decoder.isHardware();

	double ssimSum = 0.0;
	for (const UnitOutput& output : outputs) {
		result.totalBytes += output.bytes;
		++result.formatCounts[output.family];
		result.ssimMin = std::min(result.ssimMin, output.ssim);
		ssimSum += output.ssim;
		if (!output.met)
			++result.misses;
	}

	result.ssimMean = outputs.empty() ? 1.0f : static_cast<float>(ssimSum / static_cast<double>(outputs.size()));
	result.estimatedVramMiB = static_cast<double>(vramBytes) / 1048576.0;
	const int budgetMiB = settings.vramBudgetMiB > 0 ? settings.vramBudgetMiB : gpu->getDedicatedVideoMemoryMiB() * 9 / 10;
	if (budgetMiB > 0 && result.estimatedVramMiB > budgetMiB)
		result.warnings.push_back(std::format("Estimated VRAM {:.0f} MiB exceeds the {} MiB budget; lower the resolution, fps or raise the merge threshold.", result.estimatedVramMiB, budgetMiB));

	const AudioStageOutput audioStage = audioFuture.get();
	result.audio = audioStage.result;
	result.warnings.insert(result.warnings.end(), audioStage.warnings.begin(), audioStage.warnings.end());

	Manifest manifest;
	manifest.hasAudio = audioStage.result.banksBuilt;
	manifest.audioInfo = audioStage.info;
	manifest.width = width;
	manifest.height = height;
	manifest.frameRate = fps;
	manifest.duration = static_cast<double>(totalTicks) / fps;
	manifest.sheets = sheets;
	manifest.block = patchFrameCount > 0 ? block : 0;
	for (const FrameRecord& record : frames) {
		if (record.key < 0) {
			manifest.frames.push_back({ record.sheet, record.tile });
			continue;
		}

		std::vector<int> entry = { -1, record.key };
		entry.insert(entry.end(), record.cells.begin(), record.cells.end());
		manifest.frames.push_back(std::move(entry));
	}

	manifest.timeline = timeline;

	const base::JSONValue serialized = manifest.serialize();
	base::JSONObject object = *serialized.get<base::JSONObject>();
	base::JSONValue encoding = settings.serialize();
	base::JSONObject encodingObject = *encoding.get<base::JSONObject>();
	encodingObject.erase("inputPath");
	object.insert("encoding", base::JSONValue::fromObject(std::move(encodingObject)));

	const std::string json = base::JSONValue::fromObject(std::move(object)).dump(true, '\t');
	if (!this->fileSystem_.writeFile(std::filesystem::path(settings.outputDir) / "video.json", json.data(), json.size())) {
		discardOutput();
		fail("Could not write video.json");
		return;
	}

	result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
	LOG_INFO(CATEGORY_VIDEO, "Converted {} ticks ({} unique, {} sheets, {} bytes) in {:.1f} s; decode: {}", result.frames, result.uniqueFrames, result.sheets, result.totalBytes, result.seconds, result.hardwareDecode ? "d3d11va" : "software");

	this->update([&](ConvertProgress& progress) -> void {
		progress.state = "done";
		progress.stage = "Done";
		progress.framesDone = totalTicks;
		progress.uniqueFrames = uniqueCount;
		progress.bytesWritten = result.totalBytes;
		progress.etaSeconds = 0.0;
		progress.warnings = result.warnings;
		progress.result = result;
	});

	if (finishedHandler_)
		finishedHandler_(settings.outputDir);
}
