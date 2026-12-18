#include "ApiRegistry.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <algorithm>
#include <cctype>
#include <exception>
#include <format>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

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

[[nodiscard]] static std::string capitalise(std::string text) {
	if (!text.empty())
		text.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(text.front())));

	return text;
}

[[nodiscard]] static std::string trim(const std::string& text) {
	const size_t first = text.find_first_not_of(' ');
	if (first == std::string::npos)
		return std::string();

	return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

// Splits at the commas that are not inside braces, brackets or angle brackets.
[[nodiscard]] static std::vector<std::string> splitTopLevel(const std::string& text) {
	std::vector<std::string> parts;
	int depth = 0;
	size_t start = 0;
	for (size_t index = 0; index < text.size(); ++index) {
		const char character = text[index];
		if (character == '{' || character == '[' || character == '<' || character == '(')
			++depth;
		else if (character == '}' || character == ']' || character == '>' || character == ')')
			--depth;
		else if (character == ',' && depth == 0) {
			parts.push_back(trim(text.substr(start, index - start)));
			start = index + 1;
		}
	}

	parts.push_back(trim(text.substr(start)));
	return parts;
}

// The `---@class` blocks that the inline `{ field: type }` types of the operations turn into.
struct MetaClasses {
	std::map<std::string, std::string> nameByObject;
	std::set<std::string> names;
	std::string blocks;
};

// Replaces every `{ field: type, ... }` in a type by the name of a class with those fields. Only a whole type shares its class with another operation: `view.set` returns what `view.get` does.
[[nodiscard]] static std::string hoistObjects(const std::string& type, const std::string& name, MetaClasses& classes, bool isShared) {
	std::string result;
	size_t index = 0;
	while (index < type.size()) {
		if (type[index] != '{') {
			result += type[index++];
			continue;
		}

		int depth = 0;
		size_t end = index;
		for (; end < type.size(); ++end) {
			if (type[end] == '{')
				++depth;
			else if (type[end] == '}' && --depth == 0)
				break;
		}

		const std::string object = type.substr(index, end - index + 1);
		index = end + 1;

		const auto known = classes.nameByObject.find(object);
		if (isShared && known != classes.nameByObject.end()) {
			result += known->second;
			continue;
		}

		std::string className = name;
		for (int number = 2; classes.names.contains(className); ++number)
			className = std::format("{}{}", name, number);

		classes.names.insert(className);
		if (isShared)
			classes.nameByObject[object] = className;

		std::string fields;
		for (const std::string& field : splitTopLevel(object.substr(1, object.size() - 2))) {
			const size_t colon = field.find(':');
			if (colon == std::string::npos)
				continue;

			const std::string fieldName = trim(field.substr(0, colon));
			std::string bare = fieldName;
			if (!bare.empty() && bare.back() == '?')
				bare.pop_back();

			fields += std::format("---@field {} {}\n", fieldName, hoistObjects(trim(field.substr(colon + 1)), className + capitalise(bare), classes, false));
		}

		classes.blocks += std::format("---@class {}\n{}\n", className, fields);
		result += className;
	}

	return result;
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

	MetaClasses classes;
	for (const std::string& space : this->getNamespaces()) {
		meta += std::format("---@class reguieditor.{}\n", space);
		meta += std::format("reguieditor.{} = {{}}\n\n", space);

		for (const ApiOperation& operation : this->operations_) {
			if (operation.getNamespace() != space)
				continue;

			const std::string className = std::format("reguieditor.{}.{}", space, capitalise(operation.getFunction()));
			const std::string returns = operation.returns.empty() ? std::string() : hoistObjects(operation.returns, className + "Result", classes, true);

			const bool hasParameterTable = !operation.isNative() && !operation.params.empty();
			if (hasParameterTable) {
				classes.blocks += std::format("---@class {}Parameters\n", className);
				for (const ApiParam& param : operation.params)
					classes.blocks += std::format("---@field {}{} {} {}\n", param.name, param.isRequired ? "" : "?", toLuaType(param), singleLine(param.description));

				classes.blocks += "\n";
			}

			meta += classes.blocks;
			classes.blocks.clear();

			if (!operation.description.empty())
				meta += "---" + singleLine(operation.description) + "\n";

			std::string parameters;
			if (operation.isNamedOnly()) {
				meta += "---Takes one table of named parameters.\n";
				meta += std::format("---@param parameters {}Parameters\n", className);
				parameters = "parameters";
			} else {
				if (hasParameterTable)
					meta += "---Called with one table of named parameters, or with the parameters in order.\n";

				for (const ApiParam& param : operation.params) {
					meta += std::format("---@param {}{} {}{}\n", param.name, param.isRequired ? "" : "?", toLuaType(param), param.description.empty() ? "" : " # " + singleLine(param.description));
					parameters += (parameters.empty() ? "" : ", ") + param.name;
				}
			}

			if (!returns.empty())
				meta += std::format("---@return {}{}\n", returns, operation.returnsDescription.empty() ? "" : " # " + singleLine(operation.returnsDescription));

			if (hasParameterTable && !operation.isNamedOnly())
				meta += std::format("---@overload fun(parameters: {}Parameters){}\n", className, returns.empty() ? std::string() : ": " + returns);

			meta += std::format("function reguieditor.{}.{}({}) end\n\n", space, operation.getFunction(), parameters);
		}
	}

	return meta;
}
