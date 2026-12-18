#include "ScriptApi.hpp"

#include "ApiHelpers.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <Scripting/Api/ApiRegistry.hpp>
#include <Scripting/LuaRuntime.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

using base::JSONArray;
using base::JSONObject;
using base::JSONValue;
using editor::ApiHelpers;
using scripting::ApiResult;

constexpr size_t MAX_RUN_OUTPUT_LINES = 500;
constexpr size_t MAX_READ_LIMIT = 1000;
constexpr const char* DEFAULT_META_PATH = "$RGE_DATA/Scripts/reguieditor.meta.lua";

[[nodiscard]] static const char* getSeverityName(base::LogSeverity severity) {
	switch (severity) {
	case base::LogSeverity::Warning: return "warning";
	case base::LogSeverity::Error: return "error";
	default: return "info";
	}
}

// The logger puts "File.cpp:12 " before the message of a warning or an error; the reader does not need it.
[[nodiscard]] static std::string stripSource(const std::string& message) {
	const size_t dot = message.find(".cpp:");
	if (dot == std::string::npos || dot > 40)
		return message;

	const size_t space = message.find(' ', dot);
	return space == std::string::npos ? message : message.substr(space + 1);
}

// Whole numbers as integers, so 2 does not read 2.0.
static void normalizeNumbers(JSONValue& value) {
	if (const double* number = value.get<double>()) {
		if (*number == std::trunc(*number) && std::abs(*number) < 1.0e9)
			value = JSONValue(static_cast<int>(*number));
	} else if (JSONArray* array = value.get<JSONArray>()) {
		for (JSONValue& entry : *array)
			normalizeNumbers(entry);
	} else if (JSONObject* object = value.get<JSONObject>()) {
		for (auto& [key, entry] : *object)
			normalizeNumbers(entry);
	}
}

[[nodiscard]] static std::string formatEntry(const base::Logger::Entry& entry) {
	const char* label = entry.severity == base::LogSeverity::Warning ? " WARNING:" : entry.severity == base::LogSeverity::Error ? " ERROR:" : "";
	return std::format("[{}]{} {}", entry.category, label, stripSource(entry.message));
}

// What the code logged while it ran, as lines; `errors` gets the error lines on their own.
static JSONValue collectOutput(uint64_t before, std::string& errors) {
	JSONArray lines;
	for (const base::Logger::Entry& entry : base::Logger::getInstance().readHistory(before, MAX_RUN_OUTPUT_LINES)) {
		lines.push_back(JSONValue(formatEntry(entry)));

		if (entry.severity == base::LogSeverity::Error)
			errors += (errors.empty() ? "" : "\n") + stripSource(entry.message);
	}

	return JSONValue(std::move(lines));
}

void editor::registerScriptApi(scripting::ApiRegistry& api, const ScriptApiDeps& deps) {
	scripting::LuaRuntime& lua = deps.lua;
	platform::FileSystem& fileSystem = deps.fileSystem;
	scripting::ApiRegistry* registry = &api;

	ApiHelpers::add(api, "lua.run", "Runs Lua in the editor's scripting VM, the one the console uses and the sm.regui mod lives in. `print` and the log lines the code causes come back in `output`. The code is tried as an expression first, so `1 + 1` gives 2.",
		{ ApiHelpers::param("code", "string", "The Lua source.") },
		"{ results: any[], output: string[] }", "The values the code gave, and what it logged.", false, true,
		[&lua](const JSONValue& arguments) -> ApiResult {
			scripting::LuaVm* vm = lua.getReGuiVM();
			if (!vm)
				return ApiResult::fail("No Lua VM is running.");

			const uint64_t before = base::Logger::getInstance().getLastSequence();

			std::vector<JSONValue> results;
			const bool succeeded = vm->evaluate(ApiHelpers::getString(arguments, "code"), "=mcp", results);

			std::string errors;
			JSONValue output = collectOutput(before, errors);
			if (!succeeded)
				return ApiResult::fail(errors.empty() ? "The code failed." : errors);

			JSONObject result;
			JSONValue values = JSONValue(JSONArray(results.begin(), results.end()));
			normalizeNumbers(values);
			result["results"] = std::move(values);
			result["output"] = std::move(output);
			return ApiResult::ok(JSONValue(std::move(result)));
		});

	ApiHelpers::add(api, "lua.run_file", "Runs a Lua file in the editor's scripting VM.", { ApiHelpers::param("path", "string", "The file, e.g. $CONTENT_<mod id>/Scripts/test.lua.") },
		"{ output: string[] }", "What the script logged.", false, true,
		[&lua](const JSONValue& arguments) -> ApiResult {
			const uint64_t before = base::Logger::getInstance().getLastSequence();
			const bool succeeded = lua.runFile(ApiHelpers::getString(arguments, "path"));

			std::string errors;
			JSONValue output = collectOutput(before, errors);
			if (!succeeded)
				return ApiResult::fail(errors.empty() ? "The script failed." : errors);

			JSONObject result;
			result["output"] = std::move(output);
			return ApiResult::ok(JSONValue(std::move(result)));
		});

	ApiHelpers::add(api, "addon.list", "Lists the addons: the mods that have a reguieditor.config.json.", {},
		"{ id: string, name: string, enabled: boolean, loaded: boolean, error: string }[]", "Whether it is turned on, whether it is running, and why it is not when it should be.", true, false,
		[&lua](const JSONValue&) -> ApiResult {
			JSONArray addons;
			for (const scripting::LuaRuntime::AddonInfo& info : lua.getAddons()) {
				JSONObject item;
				item["id"] = JSONValue(info.id.toString());
				item["name"] = JSONValue(info.name);
				item["enabled"] = JSONValue(info.enabled);
				item["loaded"] = JSONValue(info.loaded);
				item["error"] = JSONValue(info.error);
				addons.push_back(JSONValue(std::move(item)));
			}

			return ApiResult::ok(JSONValue(std::move(addons)));
		});

	ApiHelpers::add(api, "addon.set_enabled", "Turns an addon on or off, and remembers it. Turning one off is refused while the open layout has its widgets.",
		{ ApiHelpers::param("id", "string", "The id of the addon, as listed by addon.list."),
		  ApiHelpers::param("enabled", "boolean", "True to turn it on, false to turn it off.") },
		"{ }", "", false, true,
		[&lua](const JSONValue& arguments) -> ApiResult {
			const std::optional<base::Uuid> id = ApiHelpers::readId(arguments["id"]);
			if (!id)
				return ApiResult::fail("The id is not an id.");

			std::string error;
			if (!lua.setAddonEnabled(*id, ApiHelpers::getBool(arguments, "enabled", true), error))
				return ApiResult::fail(error);

			return ApiResult::ok(JSONValue(JSONObject{}));
		});

	ApiHelpers::add(api, "log.read", "Reads the editor's log. Ask for what is newer than the `last` of an earlier read to follow it.",
		{ ApiHelpers::param("after", "integer", "Only records with a higher sequence number than this.", false),
		  ApiHelpers::param("limit", "integer", "At most this many records (the newest ones), up to 1000. 100 when left out.", false),
		  ApiHelpers::param("severity", "string", "Only records of at least this severity.", false, { "info", "warning", "error" }),
		  ApiHelpers::param("category", "string", "Only records of this category, e.g. \"Lua\", \"Gui\" or \"Layout\".", false) },
		"{ last: integer, entries: { sequence: integer, severity: string, category: string, time: string, message: string }[] }", "", true, false,
		[](const JSONValue& arguments) -> ApiResult {
			const uint64_t after = static_cast<uint64_t>(std::max(0.0, ApiHelpers::getNumber(arguments, "after", 0.0)));
			const size_t limit = static_cast<size_t>(std::clamp(ApiHelpers::getNumber(arguments, "limit", 100.0), 1.0, static_cast<double>(MAX_READ_LIMIT)));
			const std::string severity = ApiHelpers::getString(arguments, "severity", "info");
			const std::string category = ApiHelpers::getString(arguments, "category");

			const base::LogSeverity minimum = severity == "error" ? base::LogSeverity::Error : severity == "warning" ? base::LogSeverity::Warning : base::LogSeverity::Info;

			JSONArray entries;
			uint64_t last = after;
			for (const base::Logger::Entry& entry : base::Logger::getInstance().readHistory(after, MAX_READ_LIMIT * 10)) {
				last = std::max(last, entry.sequence);
				if (entry.severity < minimum || (!category.empty() && entry.category != category))
					continue;

				JSONObject item;
				item["sequence"] = JSONValue::from(entry.sequence);
				item["severity"] = JSONValue(getSeverityName(entry.severity));
				item["category"] = JSONValue(entry.category);
				item["time"] = JSONValue(entry.header.substr(0, 8));
				item["message"] = JSONValue(stripSource(entry.message));
				entries.push_back(JSONValue(std::move(item)));
			}

			if (entries.size() > limit)
				entries.erase(entries.begin(), entries.end() - static_cast<std::ptrdiff_t>(limit));

			JSONObject result;
			result["last"] = JSONValue::from(last);
			result["entries"] = JSONValue(std::move(entries));
			return ApiResult::ok(JSONValue(std::move(result)));
		});

	ApiHelpers::add(api, "meta.get", "The Lua language server's `---@meta` file that describes everything under `reguieditor`, made from the operations the editor has right now.", {},
		"string", "The text of the file.", true, false,
		[registry](const JSONValue&) -> ApiResult { return ApiResult::ok(JSONValue(registry->generateLuaMeta(scripting::EDITOR_VERSION))); });

	ApiHelpers::add(api, "meta.generate", "Writes the meta file that describes `reguieditor` for the Lua language server (add its folder to `Lua.workspace.library`).",
		{ ApiHelpers::param("path", "string", std::format("Where to write it; {} when left out.", DEFAULT_META_PATH), false) },
		"{ path: string, operations: integer }", "", false, true,
		[registry, &fileSystem](const JSONValue& arguments) -> ApiResult {
			const std::string path = ApiHelpers::getString(arguments, "path", DEFAULT_META_PATH);
			if (platform::FileSystem::isGameDirectory(path))
				return ApiResult::fail("The game's own files are read-only. Choose another place.");

			const std::string text = registry->generateLuaMeta(scripting::EDITOR_VERSION);
			if (!fileSystem.writeFile(path, text.data(), text.size()))
				return ApiResult::fail(std::format("'{}' could not be written.", path));

			JSONObject result;
			result["path"] = JSONValue(path);
			result["operations"] = JSONValue(static_cast<int>(registry->getAll().size()));
			return ApiResult::ok(JSONValue(std::move(result)));
		});
}
