#include "ApiRegistry.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <algorithm>
#include <exception>
#include <format>
#include <string>
#include <string_view>

std::string scripting::ApiOperation::getNamespace() const {
	const size_t dot = this->name.find('.');
	return dot == std::string::npos ? std::string() : this->name.substr(0, dot);
}

std::string scripting::ApiOperation::getFunction() const {
	const size_t dot = this->name.find('.');
	return dot == std::string::npos ? this->name : this->name.substr(dot + 1);
}

void scripting::ApiRegistry::add(ApiOperation operation) {
	if (operation.getNamespace().empty() || operation.getFunction().empty()) {
		LOG_ERROR(CATEGORY_LUA, "The API operation '{}' needs a namespace and a function.", operation.name);
		return;
	}

	if (this->find(operation.name)) {
		LOG_ERROR(CATEGORY_LUA, "The API operation '{}' is already registered.", operation.name);
		return;
	}

	this->operations_.push_back(std::move(operation));
}

const scripting::ApiOperation* scripting::ApiRegistry::find(std::string_view name) const {
	for (const ApiOperation& operation : this->operations_) {
		if (operation.name == name)
			return &operation;
	}

	return nullptr;
}

std::vector<std::string> scripting::ApiRegistry::getNamespaces() const {
	std::vector<std::string> namespaces;
	for (const ApiOperation& operation : this->operations_) {
		const std::string name = operation.getNamespace();
		if (std::find(namespaces.begin(), namespaces.end(), name) == namespaces.end())
			namespaces.push_back(name);
	}

	return namespaces;
}

[[nodiscard]] static bool matchesType(const base::JSONValue& value, const std::string& type) {
	if (type == "any")
		return true;
	if (type == "string")
		return value.isType(base::JSONType::String);
	if (type == "boolean")
		return value.isType(base::JSONType::Boolean);
	if (type == "object")
		return value.isType(base::JSONType::Object);
	if (type == "array")
		return value.isType(base::JSONType::Array);
	if (type == "number")
		return value.isType(base::JSONType::Integer) || value.isType(base::JSONType::FloatingPoint);
	if (type == "integer") {
		double number = 0.0;
		return (value.isType(base::JSONType::Integer) || value.isType(base::JSONType::FloatingPoint)) && value.get(number) && number == static_cast<double>(static_cast<long long>(number));
	}

	return false;
}

scripting::ApiResult scripting::ApiRegistry::invoke(const ApiOperation& operation, const base::JSONValue& arguments) const {
	if (!operation.handler)
		return ApiResult::fail(std::format("'{}' can only be called from a script.", operation.name));

	base::JSONObject empty;
	const base::JSONObject* given = &empty;
	if (!arguments.isType(base::JSONType::None) && !arguments.isType(base::JSONType::Null)) {
		given = arguments.get<base::JSONObject>();
		if (!given)
			return ApiResult::fail("The arguments must be an object with the parameters by name.");
	}

	for (const auto& [key, value] : *given) {
		const auto known = std::find_if(operation.params.begin(), operation.params.end(), [&key](const ApiParam& param) -> bool { return param.name == key; });
		if (known == operation.params.end()) {
			std::string names;
			for (const ApiParam& param : operation.params)
				names += (names.empty() ? "" : ", ") + param.name;

			return ApiResult::fail(std::format("'{}' has no parameter '{}'. Its parameters: {}.", operation.name, key, names.empty() ? "none" : names));
		}
	}

	for (const ApiParam& param : operation.params) {
		const auto found = given->find(param.name);
		const bool isGiven = found != given->end() && !found->second.isType(base::JSONType::Null);
		if (!isGiven) {
			if (param.isRequired)
				return ApiResult::fail(std::format("'{}' needs the parameter '{}' ({}).", operation.name, param.name, param.type));

			continue;
		}

		if (!matchesType(found->second, param.type))
			return ApiResult::fail(std::format("The parameter '{}' of '{}' must be a {}.", param.name, operation.name, param.type));

		if (!param.allowed.empty()) {
			const std::string* text = found->second.get<std::string>();
			if (!text || std::find(param.allowed.begin(), param.allowed.end(), *text) == param.allowed.end()) {
				std::string values;
				for (const std::string& allowed : param.allowed)
					values += (values.empty() ? "" : ", ") + allowed;

				return ApiResult::fail(std::format("The parameter '{}' of '{}' must be one of: {}.", param.name, operation.name, values));
			}
		}
	}

	// A handler that trips over an argument must not take the editor down with it.
	try {
		return operation.handler(base::JSONValue(*given));
	} catch (const std::exception& exception) {
		return ApiResult::fail(std::format("'{}' failed: {}", operation.name, exception.what()));
	}
}

[[nodiscard]] static std::string toLuaType(const scripting::ApiParam& param) {
	if (!param.allowed.empty()) {
		std::string type;
		for (const std::string& value : param.allowed)
			type += (type.empty() ? "" : "|") + std::string("\"") + value + "\"";

		return type;
	}

	if (param.type == "object") return "table";
	if (param.type == "array") return "any[]";
	return param.type;
}

[[nodiscard]] static std::string singleLine(std::string text) {
	std::replace(text.begin(), text.end(), '\n', ' ');
	return text;
}

std::string scripting::ApiRegistry::generateLuaMeta(const std::string& version) const {
	std::string meta;
	meta += "---@meta\n";
	meta += "-- Generated by the ReGui Layout Editor (reguieditor.meta.generate). Do not edit: it is written again whenever the editor makes it.\n\n";

	meta += "---The editor that runs your script.\n";
	meta += "---@class reguieditor\n";
	meta += std::format("---@field version string The editor's version, \"{}\".\n", version);
	for (const std::string& space : this->getNamespaces())
		meta += std::format("---@field {} reguieditor.{}\n", space, space);

	meta += "reguieditor = {}\n\n";
	meta += "---@alias WidgetId string The unique id of a widget, as text.\n\n";

	for (const std::string& space : this->getNamespaces()) {
		meta += std::format("---@class reguieditor.{}\n", space);
		meta += std::format("reguieditor.{} = {{}}\n\n", space);

		for (const ApiOperation& operation : this->operations_) {
			if (operation.getNamespace() != space)
				continue;

			if (!operation.description.empty())
				meta += "---" + singleLine(operation.description) + "\n";

			if (operation.isNative()) {
				for (const ApiParam& param : operation.params)
					meta += std::format("---@param {}{} {} {}\n", param.name, param.isRequired ? "" : "?", toLuaType(param), singleLine(param.description));
			} else {
				if (!operation.params.empty())
					meta += "---Called with one table of named parameters, or with the parameters in order.\n";

				for (const ApiParam& param : operation.params)
					meta += std::format("---@param {}{} {} {}\n", param.name, param.isRequired ? "" : "?", toLuaType(param), singleLine(param.description));
			}

			if (!operation.returns.empty())
				meta += std::format("---@return {} {}\n", operation.returns, singleLine(operation.returnsDescription));

			std::string parameters;
			std::string table;
			for (const ApiParam& param : operation.params) {
				parameters += (parameters.empty() ? "" : ", ") + param.name;
				table += (table.empty() ? "" : ", ") + param.name + (param.isRequired ? "" : "?") + ": " + toLuaType(param);
			}

			if (!operation.isNative() && !operation.params.empty()) {
				const std::string returns = operation.returns.empty() ? std::string() : ": " + operation.returns;
				meta += std::format("---@overload fun(parameters: {{ {} }}){}\n", table, returns);
			}

			meta += std::format("function reguieditor.{}.{}({}) end\n\n", space, operation.getFunction(), parameters);
		}
	}

	return meta;
}
