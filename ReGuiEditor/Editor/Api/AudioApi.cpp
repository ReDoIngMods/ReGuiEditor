#include "AudioApi.hpp"

#include "ApiHelpers.hpp"

#include <Platform/Audio/AudioEngine.hpp>

#include <Scripting/Api/ApiRegistry.hpp>

#include <string>
#include <unordered_map>

using base::JSONObject;
using base::JSONValue;
using editor::ApiHelpers;
using scripting::ApiResult;

void editor::registerAudioApi(scripting::ApiRegistry& api, platform::AudioEngine& audio) {
	ApiHelpers::add(api, "audio.state", "What the sound engine is doing: whether FMOD loaded, the banks, and how many sounds played so far.",
		{}, "table", "{ available, ready, enabled, active, banksLoaded, playing, totalPlayed, lastError }", true, false,
		[&audio](const JSONValue&) -> ApiResult {
			const platform::AudioState state = audio.getState();

			JSONObject result;
			result["available"] = JSONValue(state.available);
			result["ready"] = JSONValue(state.ready);
			result["enabled"] = JSONValue(state.enabled);
			result["active"] = JSONValue(state.active);
			result["banksLoaded"] = JSONValue(static_cast<double>(state.banksLoaded));
			result["playing"] = JSONValue(static_cast<double>(state.playing));
			result["totalPlayed"] = JSONValue(static_cast<double>(state.totalPlayed));
			result["lastError"] = JSONValue(state.lastError);
			return ApiResult::ok(JSONValue(std::move(result)));
		});

	ApiHelpers::add(api, "audio.play", "Plays an FMOD event now, even when no Test Mode is open. Sound must be on in the settings.",
		{ ApiHelpers::param("event", "string", "The event, like event:/ui/click."), ApiHelpers::param("parameters", "object", "Event parameters by name, as numbers.", false) },
		"integer", "The handle of the sound; 0 when nothing was played.", false, false,
		[&audio](const JSONValue& arguments) -> ApiResult {
			std::unordered_map<std::string, float> parameters;
			if (const JSONObject* object = arguments["parameters"].get<JSONObject>()) {
				for (const auto& [name, value] : *object) {
					double number = 0.0;
					if (value.get(number))
						parameters[name] = static_cast<float>(number);
				}
			}

			return ApiResult::ok(JSONValue(static_cast<double>(audio.play(ApiHelpers::getString(arguments, "event"), parameters, 0.0f, true))));
		});

	ApiHelpers::add(api, "audio.stop_all", "Stops every sound.", {}, "", "", false, false,
		[&audio](const JSONValue&) -> ApiResult {
			audio.stopAll();
			return ApiResult::ok();
		});
}
