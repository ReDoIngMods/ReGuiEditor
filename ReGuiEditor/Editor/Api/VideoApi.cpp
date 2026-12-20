#include "VideoApi.hpp"

#include "ApiHelpers.hpp"

#include <GameGui/GameGui.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <Scripting/Api/ApiRegistry.hpp>

#include <Video/Converter.hpp>
#include <Video/Decoder.hpp>
#include <Video/VideoTypes.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

using base::JSONArray;
using base::JSONObject;
using base::JSONValue;
using editor::ApiHelpers;
using scripting::ApiResult;

namespace {
	struct SettingField {
		const char* name;
		const char* type;
		const char* description;
	};

	// Every ConvertSettings field, in the order of the struct.
	constexpr SettingField SETTING_FIELDS[] = {
		{ "inputPath", "string", "The video file on disk (mp4, mov, mkv, webm, avi)." },
		{ "outputDir", "string", "Virtual path of the .revideo folder to write, e.g. $CONTENT_<mod id>/Videos/intro.revideo. Must be in a mod, not in the game's files." },
		{ "startSeconds", "number", "Where to start in the video, in seconds. 0 by default." },
		{ "endSeconds", "number", "Where to stop, in seconds; 0 = the end." },
		{ "maxHeight", "integer", "Output height in pixels; never upscales." },
		{ "maxWidth", "integer", "Output width limit; 0 = from the aspect ratio." },
		{ "fps", "number", "Output frames per second, capped at the source rate." },
		{ "targetSsim", "number", "The lowest SSIM (0-1) an encoded picture may have." },
		{ "mergeSsim", "number", "Frames at least this similar to the last kept frame are merged into it, for at most maxHoldTicks ticks in a row." },
		{ "holdSsim", "number", "Frames at least this similar to the last kept frame are merged into it however long the hold gets (a still picture). Should be above mergeSsim." },
		{ "maxHoldTicks", "integer", "Longest hold of a frame that only moved a little, in ticks (1 / fps seconds); keeps slow motion smooth. 0 = no limit." },
		{ "framesPerSheet", "integer", "Frames per sprite sheet; 1 = one file per frame." },
		{ "maxSheetSize", "integer", "Largest side of a sheet, in pixels." },
		{ "webpLossy", "boolean", "Try lossy WebP." },
		{ "webpLossless", "boolean", "Try lossless WebP (for pictures with few colours)." },
		{ "png8", "boolean", "Try 8-bit PNG (for pictures with few colours)." },
		{ "jpeg", "boolean", "Try JPEG." },
		{ "jxr", "boolean", "Try JPEG XR." },
		{ "losslessMaxColors", "integer", "Lossless formats are only tried up to this many colours." },
		{ "webpEffort", "integer", "WebP effort, 0 (fast) to 6 (small)." },
		{ "webpPreset", "string", "libwebp tuning: \"default\", \"picture\", \"photo\", \"drawing\", \"icon\" or \"text\"." },
		{ "webpSharpYuv", "boolean", "Use sharp YUV conversion in WebP." },
		{ "webpQualityMin", "integer", "Lowest WebP quality to search." },
		{ "webpQualityMax", "integer", "Highest WebP quality to search." },
		{ "jpegQualityMin", "integer", "Lowest JPEG quality to search." },
		{ "jpegQualityMax", "integer", "Highest JPEG quality to search." },
		{ "jpegSubsampling", "string", "\"420\" or \"444\"." },
		{ "maxSearchSteps", "integer", "Encodes tried per picture to find the quality." },
		{ "ssimTolerance", "number", "The quality search stops once a result is this close above the target SSIM." },
		{ "diffFrames", "boolean", "Store most frames as P-frames: only the cells of the picture that changed since the frame before, drawn over the last I-frame (a whole picture)." },
		{ "diffBlock", "integer", "Side of a P-frame cell in pixels (rounded up to a multiple of 16)." },
		{ "keyInterval", "integer", "Most frames between two I-frames." },
		{ "diffThreshold", "integer", "Largest difference of a colour channel (0-255) that still counts as unchanged." },
		{ "diffMaxArea", "number", "A frame that would leave more of the picture than this (0-1) changed since the last I-frame is an I-frame instead." },
		{ "diffMaxCost", "number", "A frame whose changed cells hold more than this part (0-1) of the picture's detail is an I-frame instead." },
		{ "threads", "integer", "Encoder threads; 0 = automatic." },
		{ "vramBudgetMiB", "integer", "A warning is given when the estimated VRAM in game exceeds this; 0 (the default) is 90% of the graphics card's memory." },
		{ "forceSoftwareDecode", "boolean", "Decode on the CPU even when the GPU can." },
		{ "bankWriterDisabled", "boolean", "Skip making the FMOD bank (the soundtrack is still exported as audio.wav)." },
		{ "audio", "string", "\"auto\" (wav and FMOD bank), \"wav\" or \"off\"." },
		{ "audioSampleRate", "integer", "Soundtrack sample rate: 22050, 24000, 32000, 44100 or 48000." },
		{ "audioChannels", "string", "\"source\" or \"mono\"." },
		{ "audioCodec", "string", "\"pcm16\" or \"ima\"." },
		{ "bankName", "string", "Name of the bank; empty = made from the mod and the folder." },
		{ "eventName", "string", "Name of the audio event; empty = made from the folder." },
	};

	JSONValue warningsToJson(const std::vector<std::string>& warnings) {
		JSONArray array;
		for (const std::string& warning : warnings)
			array.push_back(JSONValue(warning));

		return JSONValue(std::move(array));
	}

	JSONValue resultToJson(const video::ConvertResult& result) {
		JSONObject object;
		object["width"] = JSONValue(result.width);
		object["height"] = JSONValue(result.height);
		object["frames"] = JSONValue(result.frames);
		object["uniqueFrames"] = JSONValue(result.uniqueFrames);
		object["sheets"] = JSONValue(result.sheets);
		object["keyFrames"] = JSONValue(result.keyFrames);
		object["patchFrames"] = JSONValue(result.patchFrames);
		object["totalBytes"] = JSONValue::from(result.totalBytes);
		object["estimatedVramMiB"] = JSONValue(result.estimatedVramMiB);

		JSONObject counts;
		for (const auto& [family, count] : result.formatCounts)
			counts[family] = JSONValue(count);

		object["formatCounts"] = JSONValue(std::move(counts));
		object["ssimMin"] = JSONValue(static_cast<double>(result.ssimMin));
		object["ssimMean"] = JSONValue(static_cast<double>(result.ssimMean));
		object["misses"] = JSONValue(result.misses);
		object["seconds"] = JSONValue(result.seconds);
		object["hardwareDecode"] = JSONValue(result.hardwareDecode);

		JSONObject audio;
		audio["wav"] = JSONValue(result.audio.wav);
		audio["bankPath"] = JSONValue(result.audio.bankPath);
		audio["banksBuilt"] = JSONValue(result.audio.banksBuilt);
		audio["effect"] = JSONValue(result.audio.effect);
		object["audio"] = JSONValue(std::move(audio));
		object["warnings"] = warningsToJson(result.warnings);
		return JSONValue(std::move(object));
	}
}

void editor::registerVideoApi(scripting::ApiRegistry& api, const VideoApiDeps& deps) {
	platform::FileSystem& fileSystem = deps.fileSystem;
	base::ICache& cache = deps.cache;
	gamegui::GameGui& gameGui = deps.gameGui;

	// Jobs live as long as the editor; a finished one is a few kilobytes.
	struct Jobs {
		std::map<int, std::shared_ptr<video::Converter>> converters;
		int next = 1;
	};
	const auto jobs = std::make_shared<Jobs>();

	ApiHelpers::add(api, "video.probe", "Reads a video file's headers: size, frame rate, duration, whether it has sound, and whether the GPU can decode its codec.",
		{ ApiHelpers::param("path", "string", "The video file on disk.") },
		"{ width: integer, height: integer, fps: number, duration: number, hasAudio: boolean, codec: string, hardwareDecode: boolean }", "", true, false,
		[](const JSONValue& arguments) -> ApiResult {
			video::ProbeInfo info;
			std::string error;
			if (!video::probe(ApiHelpers::getString(arguments, "path"), info, error))
				return ApiResult::fail(error);

			JSONObject result;
			result["width"] = JSONValue(info.width);
			result["height"] = JSONValue(info.height);
			result["fps"] = JSONValue(info.fps);
			result["duration"] = JSONValue(info.duration);
			result["hasAudio"] = JSONValue(info.hasAudio);
			result["codec"] = JSONValue(info.codec);
			result["hardwareDecode"] = JSONValue(info.hardwareDecode);
			return ApiResult::ok(JSONValue(std::move(result)));
		});

	std::vector<scripting::ApiParam> convertParams;
	convertParams.push_back(ApiHelpers::param("preset", "string", "The settings to start from. \"balanced\" when left out.", false, { "small", "balanced", "high" }));
	for (const SettingField& field : SETTING_FIELDS) {
		const bool required = std::string(field.name) == "inputPath" || std::string(field.name) == "outputDir";
		convertParams.push_back(ApiHelpers::param(field.name, field.type, field.description, required));
	}

	ApiHelpers::add(api, "video.convert", "Starts converting a video into a .revideo folder and returns at once. Follow it with video.status.",
		std::move(convertParams), "{ jobId: integer }", "", false, false,
		[jobs, &fileSystem, &cache](const JSONValue& arguments) -> ApiResult {
			video::ConvertSettings settings = video::getPreset(ApiHelpers::getString(arguments, "preset", "balanced"));

			// The preset's values, overlaid with the arguments that were given.
			JSONValue merged = settings.serialize();
			JSONObject object = *merged.get<JSONObject>();
			if (const JSONObject* given = arguments.get<JSONObject>()) {
				for (const auto& [key, value] : *given) {
					if (key != "preset")
						object[key] = value;
				}
			}

			video::ConvertSettings resolved;
			if (!resolved.deserialize(JSONValue::fromObject(std::move(object))))
				return ApiResult::fail("Invalid value for '" + resolved.getFailedKey() + "'.");

			auto converter = std::make_shared<video::Converter>(fileSystem, cache);
			std::string error;
			if (!converter->start(resolved, error))
				return ApiResult::fail(error);

			const int id = jobs->next++;
			jobs->converters[id] = std::move(converter);

			JSONObject result;
			result["jobId"] = JSONValue(id);
			return ApiResult::ok(JSONValue(std::move(result)));
		});

	ApiHelpers::add(api, "video.status", "The progress of a conversion, and its result when it is done.",
		{ ApiHelpers::param("jobId", "integer", "The id video.convert returned.") },
		"{ state: string, stage: string, error: string, framesDone: integer, framesTotal: integer, uniqueFrames: integer, bytesWritten: integer, etaSeconds: number, warnings: string[], result: any }",
		"state is idle, running, done, error or cancelled; result is only there when it is done.", true, false,
		[jobs](const JSONValue& arguments) -> ApiResult {
			const auto found = jobs->converters.find(static_cast<int>(ApiHelpers::getNumber(arguments, "jobId", -1.0)));
			if (found == jobs->converters.end())
				return ApiResult::fail("There is no such job.");

			const video::ConvertProgress progress = found->second->getProgress();
			JSONObject result;
			result["state"] = JSONValue(progress.state);
			result["stage"] = JSONValue(progress.stage);
			result["error"] = JSONValue(progress.error);
			result["framesDone"] = JSONValue(progress.framesDone);
			result["framesTotal"] = JSONValue(progress.framesTotal);
			result["uniqueFrames"] = JSONValue(progress.uniqueFrames);
			result["bytesWritten"] = JSONValue::from(progress.bytesWritten);
			result["etaSeconds"] = JSONValue(progress.etaSeconds);
			result["warnings"] = warningsToJson(progress.warnings);
			if (progress.state == "done")
				result["result"] = resultToJson(progress.result);

			return ApiResult::ok(JSONValue(std::move(result)));
		});

	ApiHelpers::add(api, "video.warmTexture", "Has background threads decode an image into the editor's texture cache, so that showing it later does not stall the editor. Returns at once.",
		{ ApiHelpers::param("path", "string", "The image, as a layout would name it, e.g. $CONTENT_<id>/Samples/Videos/x.revideo/s0001.webp."),
			ApiHelpers::param("keep", "boolean", "Also hold its pixels in memory (about 15 MB for a sheet of a 720p video) for the load that is about to come. Left out: only the cache.", false) },
		"{ }", "A video widget asks for the sheets that come up a few seconds before it shows them.", true, false,
		[&gameGui](const JSONValue& arguments) -> ApiResult {
			gameGui.warmTexture(ApiHelpers::getString(arguments, "path"), ApiHelpers::getBool(arguments, "keep", false));
			return ApiResult::ok(JSONValue(JSONObject{}));
		});

	ApiHelpers::add(api, "video.cancel", "Stops a conversion and deletes what it wrote.",
		{ ApiHelpers::param("jobId", "integer", "The id video.convert returned.") },
		"{ }", "", false, true,
		[jobs](const JSONValue& arguments) -> ApiResult {
			const auto found = jobs->converters.find(static_cast<int>(ApiHelpers::getNumber(arguments, "jobId", -1.0)));
			if (found == jobs->converters.end())
				return ApiResult::fail("There is no such job.");

			found->second->cancel();
			return ApiResult::ok(JSONValue(JSONObject{}));
		});
}
