#pragma once
#include <Base/Json/JSONArchive.hpp>
#include <Base/Json/JSONConvert.hpp> // VCIC-Excluded
#include <Base/Json/JSONSerializable.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace video {
	// Chosen by the in-game spike (Step 0); see the plan for what each one means.
	inline constexpr int DEFAULT_FRAMES_PER_SHEET = 16;
	inline constexpr int MAX_SHEET_SIZE = 8192; // The game refuses textures larger than 8192 on either side (TextureUtil: "8192x8192 is the maximum size possible").
	inline constexpr const char* DEFAULT_AUDIO_CODEC = "ima"; // Verified against the game's FMOD (correlation 0.994 on a chirp, 0.9998 on a tone).

	// Everything the converter can be told. Every field is optional in JSON, so presets and MCP calls can omit fields.
	struct ConvertSettings final : base::JSONFieldSerializable {
		// Input and output
		std::string inputPath;
		std::string outputDir; // Virtual path of the .revideo folder.
		double startSeconds = 0.0;
		double endSeconds = 0.0; // 0 = to the end.

		// Picture
		int maxHeight = 720;
		int maxWidth = 0; // 0 = from the aspect ratio.
		double fps = 30.0; // Capped at the source frame rate.
		double targetSsim = 0.97;
		double mergeSsim = 0.998; // Frames at least this similar to the last kept frame are merged into it, for at most `maxHoldTicks` ticks in a row.
		double holdSsim = 0.9995; // Frames at least this similar are merged however long the hold gets (a still picture).
		int maxHoldTicks = 2; // Longest hold of a frame that only moved a little, so slow motion keeps at least fps / maxHoldTicks new frames a second; 0 = no limit.
		int framesPerSheet = DEFAULT_FRAMES_PER_SHEET; // 1 = one file per frame, no tiling.
		int maxSheetSize = 8192;

		// Candidates
		bool webpLossy = true;
		bool webpLossless = true;
		bool png8 = true;
		bool jpeg = true;
		bool jxr = true; // JPEG XR: fast to decode, and it wins now and then on noisy pictures.
		int losslessMaxColors = 4096;
		int webpEffort = 4; // 0-6
		std::string webpPreset = "picture"; // libwebp tuning: "default" | "picture" | "photo" | "drawing" | "icon" | "text"
		bool webpSharpYuv = false;
		int webpQualityMin = 5;
		int webpQualityMax = 95;
		int jpegQualityMin = 30;
		int jpegQualityMax = 95;
		std::string jpegSubsampling = "420"; // "420" or "444"
		int maxSearchSteps = 5;
		double ssimTolerance = 0.0015; // The quality search stops once a result is this close above the target SSIM.

		// I-frames and P-frames: the picture is cut into square cells. An I-frame is a whole picture. A P-frame holds only the cells that changed since the
		// frame before it, and is drawn as those cells over what is already on screen.
		bool diffFrames = true;
		int diffBlock = 64; // Side of a cell in pixels, a multiple of 16.
		int diffThreshold = 8; // Largest difference of a colour channel (0-255) that still counts as unchanged.
		double diffMaxArea = 0.5; // A frame that would leave more of the picture than this changed since the last I-frame is an I-frame instead.
		double diffMaxCost = 0.5; // A frame whose changed cells hold more than this part of the picture's detail (which is what makes a picture big) is an I-frame instead.
		int keyInterval = 150; // Most frames between two I-frames.

		// Runtime
		int threads = 0; // 0 = automatic.
		int vramBudgetMiB = 0; // 0 = 90% of the graphics card's memory.

		// Test switches; not shown in the dialog.
		bool forceSoftwareDecode = false;
		bool bankWriterDisabled = false;

		// Audio
		std::string audio = "auto"; // "auto" | "wav" | "off"
		int audioSampleRate = 32000;
		std::string audioChannels = "source"; // "source" | "mono"
		std::string audioCodec = DEFAULT_AUDIO_CODEC; // "pcm16" | "ima"
		std::string bankName;
		std::string eventName;
	protected:
		void bind(base::JSONArchive& archive) override {
			archive.optional("inputPath", this->inputPath);
			archive.optional("outputDir", this->outputDir);
			archive.optional("startSeconds", this->startSeconds);
			archive.optional("endSeconds", this->endSeconds);
			archive.optional("maxHeight", this->maxHeight);
			archive.optional("maxWidth", this->maxWidth);
			archive.optional("fps", this->fps);
			archive.optional("targetSsim", this->targetSsim);
			archive.optional("mergeSsim", this->mergeSsim);
			archive.optional("holdSsim", this->holdSsim);
			archive.optional("maxHoldTicks", this->maxHoldTicks);
			archive.optional("framesPerSheet", this->framesPerSheet);
			archive.optional("maxSheetSize", this->maxSheetSize);
			archive.optional("webpLossy", this->webpLossy);
			archive.optional("webpLossless", this->webpLossless);
			archive.optional("png8", this->png8);
			archive.optional("jpeg", this->jpeg);
			archive.optional("jxr", this->jxr);
			archive.optional("losslessMaxColors", this->losslessMaxColors);
			archive.optional("webpEffort", this->webpEffort);
			archive.optional("webpPreset", this->webpPreset);
			archive.optional("webpSharpYuv", this->webpSharpYuv);
			archive.optional("webpQualityMin", this->webpQualityMin);
			archive.optional("webpQualityMax", this->webpQualityMax);
			archive.optional("jpegQualityMin", this->jpegQualityMin);
			archive.optional("jpegQualityMax", this->jpegQualityMax);
			archive.optional("jpegSubsampling", this->jpegSubsampling);
			archive.optional("maxSearchSteps", this->maxSearchSteps);
			archive.optional("ssimTolerance", this->ssimTolerance);
			archive.optional("diffFrames", this->diffFrames);
			archive.optional("diffBlock", this->diffBlock);
			archive.optional("keyInterval", this->keyInterval);
			archive.optional("diffThreshold", this->diffThreshold);
			archive.optional("diffMaxArea", this->diffMaxArea);
			archive.optional("diffMaxCost", this->diffMaxCost);
			archive.optional("threads", this->threads);
			archive.optional("vramBudgetMiB", this->vramBudgetMiB);
			archive.optional("forceSoftwareDecode", this->forceSoftwareDecode);
			archive.optional("bankWriterDisabled", this->bankWriterDisabled);
			archive.optional("audio", this->audio);
			archive.optional("audioSampleRate", this->audioSampleRate);
			archive.optional("audioChannels", this->audioChannels);
			archive.optional("audioCodec", this->audioCodec);
			archive.optional("bankName", this->bankName);
			archive.optional("eventName", this->eventName);
		}
	};

	// "small", "balanced" (the default) or "high". An unknown name gives "balanced".
	[[nodiscard]] ConvertSettings getPreset(const std::string& name);

	// An image file. "key" sheets hold I-frames in a grid; "cells" sheets hold the cells of P-frames in a grid of (block + 2 * gutter) squares.
	struct SheetInfo final : base::JSONFieldSerializable {
		std::string file;
		std::string kind = "key";
		int columns = 1;
		int rows = 1;
		int count = 1;
		int gutter = 0; // Pixels of repeated edge around each tile; the tile at (column, row) starts at column * (width + 2 * gutter) + gutter.
	protected:
		void bind(base::JSONArchive& archive) override {
			archive.optional("file", this->file);
			archive.optional("kind", this->kind);
			archive.optional("columns", this->columns);
			archive.optional("rows", this->rows);
			archive.optional("count", this->count);
			archive.optional("gutter", this->gutter);
		}
	};

	struct AudioInfo final : base::JSONFieldSerializable {
		std::string effect;
		double duration = 0.0;
		bool controls = false; // Whether the sound has the volume and pitch parameters (banks of older conversions do not)
	protected:
		void bind(base::JSONArchive& archive) override {
			archive.optional("effect", this->effect);
			archive.optional("duration", this->duration);
			archive.optional("controls", this->controls);
		}
	};

	// video.json. `timeline` is a list of [uniqueFrameIndex, holdTicks]; one tick is 1 / frameRate seconds.
	// `frames` has one entry for each unique frame. An I-frame is [sheet, tile] (both counted from 0). A P-frame is [-1, key, cell, sheet, tile, cell, sheet, tile, ...]:
	// the unique frame of the I-frame it follows, then for each cell that changed since the frame before: the cell (row by row, counted from 0) and where its
	// picture is. The cells are `block` pixels wide and high, the ones at the right and bottom edge as much as is left.
	struct Manifest final : base::JSONFieldSerializable {
		int version = 3;
		int block = 0; // Side of a cell in pixels; 0 when the video has no P-frames.
		int width = 0;
		int height = 0;
		double duration = 0.0;
		double frameRate = 30.0;
		std::vector<SheetInfo> sheets;
		std::vector<std::vector<int>> frames;
		std::vector<std::vector<int>> timeline;
		bool hasAudio = false;
		AudioInfo audioInfo;
	protected:
		void bind(base::JSONArchive& archive) override {
			archive.optional("version", this->version);
			archive.optional("block", this->block);
			archive.optional("width", this->width);
			archive.optional("height", this->height);
			archive.optional("duration", this->duration);
			archive.optional("frameRate", this->frameRate);
			archive.optional("sheets", this->sheets);
			archive.optional("frames", this->frames);
			archive.optional("timeline", this->timeline);
			if (this->hasAudio || archive.isReading())
				archive.optional("audio", this->audioInfo);
		}
	};
}
