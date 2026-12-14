#pragma once
#include <Base/Json/JSONValue.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <Scripting/Api/ApiRegistry.hpp>

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace editor {
	// Small helpers the operations of the editor API share.
	struct ApiHelpers final {
		ApiHelpers() = delete;

		[[nodiscard]] static scripting::ApiParam param(std::string name, std::string type, std::string description, bool isRequired = true, std::vector<std::string> allowed = {}) {
			return scripting::ApiParam{ std::move(name), std::move(type), std::move(description), isRequired, std::move(allowed) };
		}

		// Registers an operation of the API.
		static void add(scripting::ApiRegistry& api, std::string name, std::string description, std::vector<scripting::ApiParam> params, std::string returns, std::string returnsDescription, bool isReadOnly, bool isDestructive, std::function<scripting::ApiResult(const base::JSONValue&)> handler) {
			scripting::ApiOperation operation;
			operation.name = std::move(name);
			operation.description = std::move(description);
			operation.params = std::move(params);
			operation.returns = std::move(returns);
			operation.returnsDescription = std::move(returnsDescription);
			operation.isReadOnly = isReadOnly;
			operation.isDestructive = isDestructive;
			operation.handler = std::move(handler);
			api.add(std::move(operation));
		}

		[[nodiscard]] static std::optional<base::Uuid> readId(const base::JSONValue& value) {
			const std::string* text = value.get<std::string>();
			return text ? base::Uuid::fromString(*text) : std::nullopt;
		}

		[[nodiscard]] static base::JSONValue toJsonIds(const std::vector<base::Uuid>& ids) {
			base::JSONArray array;
			for (const base::Uuid& id : ids)
				array.push_back(base::JSONValue(id.toString()));

			return base::JSONValue(std::move(array));
		}

		[[nodiscard]] static std::string getString(const base::JSONValue& arguments, const char* name, const std::string& fallback = {}) {
			const std::string* text = arguments[name].get<std::string>();
			return text ? *text : fallback;
		}

		[[nodiscard]] static bool getBool(const base::JSONValue& arguments, const char* name, bool fallback) {
			const bool* flag = arguments[name].get<bool>();
			return flag ? *flag : fallback;
		}

		[[nodiscard]] static double getNumber(const base::JSONValue& arguments, const char* name, double fallback) {
			double number = fallback;
			return arguments[name].get(number) ? number : fallback;
		}
	};
}
