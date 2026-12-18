#pragma once
#include <Base/Json/JSONValue.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace scripting {
	constexpr const char* EDITOR_VERSION = "0.2.0";

	// An operation with more parameters than this takes them by name only: nobody remembers the order of twelve.
	constexpr size_t MAX_POSITIONAL_PARAMS = 3;

	// What the editor offers to scripts (`reguieditor.<namespace>.<function>`) and to the MCP server (a tool for each operation) is defined once, here.
	struct ApiParam {
		std::string name;
		std::string type; // "string", "number", "integer", "boolean", "object", "array" or "any"
		std::string description;
		bool isRequired = true;
		std::vector<std::string> allowed; // The values a string may have; empty for any
	};

	struct ApiImage {
		std::string mimeType;
		std::string data; // The bytes of the file
	};

	struct ApiResult {
		base::JSONValue value;
		std::string error; // Not empty when the operation failed
		std::vector<ApiImage> images;

		[[nodiscard]] bool isOk() const { return this->error.empty(); }

		[[nodiscard]] static ApiResult ok(base::JSONValue value = base::JSONValue()) {
			ApiResult result;
			result.value = std::move(value);
			return result;
		}

		[[nodiscard]] static ApiResult fail(std::string message) {
			ApiResult result;
			result.error = std::move(message);
			return result;
		}
	};

	struct ApiOperation {
		std::string name;        // "document.open": the namespace, a dot and the function
		std::string description;
		std::vector<ApiParam> params;
		std::string returns;     // A Lua type, e.g. "{ hasLayout: boolean, path: string }"; empty when nothing is returned
		std::string returnsDescription;

		bool isReadOnly = false; // Changes nothing in the editor or on disk
		bool isDestructive = false; // Can lose work or overwrite files

		// An operation scripts can call directly: it takes the Lua state itself and is not offered to the MCP server. It has no handler.
		void* nativeFunction = nullptr;

		// Runs on the thread of the editor.
		std::function<ApiResult(const base::JSONValue& arguments)> handler;

		[[nodiscard]] std::string getNamespace() const;
		[[nodiscard]] std::string getFunction() const;
		[[nodiscard]] bool isNative() const { return this->nativeFunction != nullptr; }
		[[nodiscard]] bool isNamedOnly() const { return !this->isNative() && this->params.size() > MAX_POSITIONAL_PARAMS; }
	};

	class ApiRegistry final {
		std::vector<ApiOperation> operations_;
	public:
		// A duplicate name is logged and ignored.
		void add(ApiOperation operation);

		[[nodiscard]] const ApiOperation* find(std::string_view name) const;
		[[nodiscard]] const std::vector<ApiOperation>& getAll() const { return this->operations_; }

		// The namespaces in the order they were first added.
		[[nodiscard]] std::vector<std::string> getNamespaces() const;

		// Checks the arguments (an object, or nothing) against the parameters, then runs the handler.
		[[nodiscard]] ApiResult invoke(const ApiOperation& operation, const base::JSONValue& arguments) const;

		// The `---@meta` file that tells the Lua language server what `reguieditor` has.
		[[nodiscard]] std::string generateLuaMeta(const std::string& version) const;
	};
}
