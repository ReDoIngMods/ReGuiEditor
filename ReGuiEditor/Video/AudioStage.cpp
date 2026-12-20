#include "AudioStage.hpp"

#include "AudioExtractor.hpp"
#include "BankFormat.hpp"
#include "BankWriter.hpp"
#include "FmodRuntime.hpp"

#include <Base/Json/JSONValue.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <algorithm>
#include <filesystem>
#include <format>

using base::JSONArray;
using base::JSONObject;
using base::JSONValue;

namespace {
	constexpr const char* EFFECT_SET_FILE = "Effects/Database/EffectSets/regui_videos.effectset";
	constexpr const char* EFFECT_DATABASE_FILE = "Effects/Database/effectsets.effectdb";
	constexpr const char* EFFECT_SET_CONTENT_PATH = "$CONTENT_DATA/Effects/Database/EffectSets/regui_videos.effectset";

	// "$CONTENT_<id>/Videos/intro.revideo" -> "$CONTENT_<id>"
	std::string modRoot(const std::string& virtualPath) {
		return virtualPath.substr(0, virtualPath.find('/'));
	}

	std::string writeJson(const JSONValue& value) {
		return value.dump(true, '\t');
	}

	// Adds (or replaces) the entry that plays `eventPath` in the mod's effect set file and makes sure the database lists the file.
	bool registerEffect(platform::FileSystem& fileSystem, const std::string& root, const std::string& effectName, const std::string& eventPath, std::string& error) {
		const std::string setPath = root + "/" + EFFECT_SET_FILE;
		JSONValue setValue;
		JSONObject set;
		if (fileSystem.exists(setPath) && fileSystem.readJsonFile(setPath, setValue)) {
			if (const JSONObject* existing = setValue.get<JSONObject>())
				set = *existing;
		}

		// The part lists the parameters of the effect that go to the event, and the effect says what they are at the start.
		JSONObject audioEffect;
		audioEffect["audio"] = JSONValue(JSONArray{ JSONValue(eventPath) });
		audioEffect["parameters"] = JSONValue(JSONArray{ JSONValue(std::string(video::bank::PARAMETER_VOLUME)), JSONValue(std::string(video::bank::PARAMETER_PITCH)) });
		audioEffect["type"] = JSONValue(std::string("audio"));
		JSONObject startValues;
		startValues[video::bank::PARAMETER_VOLUME] = JSONValue(video::bank::PARAMETER_VOLUME_START);
		startValues[video::bank::PARAMETER_PITCH] = JSONValue(video::bank::PARAMETER_PITCH_START);
		JSONObject entry;
		entry["effectList"] = JSONValue(JSONArray{ JSONValue(std::move(audioEffect)) });
		entry["parameterList"] = JSONValue(std::move(startValues));
		set[effectName] = JSONValue(std::move(entry));

		const std::string setText = writeJson(JSONValue::fromObject(std::move(set)));
		if (!fileSystem.writeFile(setPath, setText.data(), setText.size())) {
			error = "Could not write " + setPath;
			return false;
		}

		const std::string databasePath = root + "/" + EFFECT_DATABASE_FILE;
		JSONValue databaseValue;
		JSONObject database;
		if (fileSystem.exists(databasePath) && fileSystem.readJsonFile(databasePath, databaseValue)) {
			if (const JSONObject* existing = databaseValue.get<JSONObject>())
				database = *existing;
		}

		JSONArray list;
		if (const JSONArray* existing = database["effectSetList"].get<JSONArray>())
			list = *existing;

		const bool listed = std::ranges::any_of(list, [](const JSONValue& item) -> bool {
			const std::string* path = item["path"].get<std::string>();
			return path && *path == EFFECT_SET_CONTENT_PATH;
		});

		if (!listed) {
			JSONObject item;
			item["path"] = JSONValue(std::string(EFFECT_SET_CONTENT_PATH));
			item["showInEditor"] = JSONValue(true);
			list.push_back(JSONValue(std::move(item)));
			database["effectSetList"] = JSONValue(std::move(list));

			const std::string databaseText = writeJson(JSONValue::fromObject(std::move(database)));
			if (!fileSystem.writeFile(databasePath, databaseText.data(), databaseText.size())) {
				error = "Could not write " + databasePath;
				return false;
			}
		}

		return true;
	}
}

std::optional<std::filesystem::path> video::findGameDirectory(platform::FileSystem& fileSystem) {
	const auto probe = fileSystem.resolve("$GAME_DATA/Audio/Banks/Master Bank.bank");
	if (!probe)
		return std::nullopt;

	return probe->parent_path().parent_path().parent_path().parent_path();
}

video::AudioStageOutput video::runAudioStage(platform::FileSystem& fileSystem, const ConvertSettings& settings) {
	AudioStageOutput output;
	if (settings.audio == "off")
		return output;

	AudioData audio;
	std::string error;
	const AudioResultKind kind = extractAudio(settings.inputPath, settings, audio, error);
	if (kind == AudioResultKind::NoAudio)
		return output;

	if (kind == AudioResultKind::Failed) {
		output.warnings.push_back("Could not read the soundtrack: " + error);
		return output;
	}

	const std::string wavPath = settings.outputDir + "/audio.wav";
	const std::vector<uint8_t> wav = makeWav(audio);
	if (!fileSystem.writeFile(wavPath, wav.data(), wav.size())) {
		output.warnings.push_back("Could not write audio.wav");
		return output;
	}

	output.hasAudio = true;
	output.result.wav = wavPath;
	output.info.duration = audio.duration;

	if (settings.audio != "auto" || settings.bankWriterDisabled || !video::bank::BANK_WRITER_ENABLED)
		return output;

	// The bank goes into the mod that holds the video.
	const std::string root = modRoot(settings.outputDir);
	if (!root.starts_with("$CONTENT_")) {
		output.warnings.push_back("FMOD banks need a mod folder; the soundtrack is exported as audio.wav only");
		return output;
	}

	JSONValue description;
	std::string modName = "mod";
	if (fileSystem.readJsonFile(root + "/description.json", description)) {
		if (const std::string* name = description["name"].get<std::string>())
			modName = *name;

		const std::string* type = description["type"].get<std::string>();
		if (!type || (*type != "Custom Game" && *type != "Blocks and Parts"))
			output.warnings.push_back("FMOD banks only load for Custom Game and Blocks and Parts mods");
	}

	const std::string folderName = std::filesystem::path(settings.outputDir).stem().string();
	BankSpec spec;
	spec.bankName = settings.bankName.empty() ? BankWriter::sanitizeName(modName) + "_" + BankWriter::sanitizeName(folderName) : settings.bankName;
	spec.eventName = settings.eventName.empty() ? folderName : settings.eventName;
	spec.pcm = audio.pcm;
	spec.sampleRate = audio.sampleRate;
	spec.channels = audio.channels;
	spec.codec = settings.audioCodec;

	if (!fileSystem.readFile("$RGE_DATA/Fmod/VideoTemplate.bank", spec.templateBank) || !fileSystem.readFile("$RGE_DATA/Fmod/VideoTemplate.strings.bank", spec.templateStrings)) {
		output.warnings.push_back("The bank template is missing; the soundtrack is exported as audio.wav only");
		return output;
	}

	std::vector<uint8_t> bank;
	std::vector<uint8_t> strings;
	BankResult built;
	if (!BankWriter::write(spec, bank, strings, error, &built)) {
		output.warnings.push_back("Could not create an audio bank (" + error + "); the soundtrack is exported as audio.wav only");
		return output;
	}

	const std::string bankPath = std::format("{}/Data/Audio/Banks/{}.bank", root, built.bankName);
	const std::string stringsPath = std::format("{}/Data/Audio/Banks/{}.strings.bank", root, built.bankName);
	if (!fileSystem.writeFile(bankPath, bank.data(), bank.size()) || !fileSystem.writeFile(stringsPath, strings.data(), strings.size())) {
		output.warnings.push_back("Could not write the audio bank; the soundtrack is exported as audio.wav only");
		return output;
	}

	const auto discardBank = [&]() -> void {
		std::error_code ignored;
		if (const auto real = fileSystem.resolve(bankPath))
			std::filesystem::remove(*real, ignored);

		if (const auto real = fileSystem.resolve(stringsPath))
			std::filesystem::remove(*real, ignored);
	};

	// The game's own FMOD has to accept it.
	const auto gameDirectory = findGameDirectory(fileSystem);
	const auto realBank = fileSystem.resolve(bankPath);
	const auto realStrings = fileSystem.resolve(stringsPath);
	if (!gameDirectory || !realBank || !realStrings) {
		discardBank();
		output.warnings.push_back("Could not find the game's FMOD; the soundtrack is exported as audio.wav only");
		return output;
	}

	FmodRuntime runtime(*gameDirectory);
	const ValidateResult check = runtime.validateBank(*realBank, *realStrings, built.eventPath);
	if (!check.loaded || !check.eventFound) {
		discardBank();
		output.warnings.push_back("Could not create an audio bank (" + check.error + "); the soundtrack is exported as audio.wav only");
		return output;
	}

	const double difference = check.lengthSeconds - audio.duration;
	LOG_INFO(CATEGORY_VIDEO, "Bank validated: {} found, length {:.3f} s (audio {:.3f} s)", built.eventPath, check.lengthSeconds, audio.duration);
	if (std::abs(difference) > 0.05)
		output.warnings.push_back(std::format("FMOD reports a length of {:.2f} s for a soundtrack of {:.2f} s", check.lengthSeconds, audio.duration));

	const std::string effectName = "ReGui Video - " + built.bankName + "/" + built.eventName;
	if (!registerEffect(fileSystem, root, effectName, built.eventPath, error)) {
		output.warnings.push_back(error);
		return output;
	}

	output.result.bankPath = bankPath;
	output.result.banksBuilt = true;
	output.result.effect = effectName;
	output.info.effect = effectName;
	output.info.controls = true;
	return output;
}
