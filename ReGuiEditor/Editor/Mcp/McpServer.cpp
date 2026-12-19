#include "McpServer.hpp"

#include <Base/Automation/Automation.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Base/Uuid/Uuid.hpp>

#include <Scripting/Api/ApiRegistry.hpp>

#include <algorithm>
#include <cctype>
#include <exception>
#include <format>
#include <string>
#include <utility>
#include <vector>

using base::JSONArray;
using base::JSONObject;
using base::JSONValue;

constexpr const char* SERVER_NAME = "reguieditor";
constexpr const char* SERVER_TITLE = "ReGui Layout Editor";

constexpr const char* INSTRUCTIONS =
	"This is the ReGui Layout Editor for Scrap Mechanic GUIs, and you control the running editor with these tools. "
	"Widgets are named by their id, a text such as \"4f0b...\", which document_tree, widget_find and widget_create return. "
	"Start with document_state, then document_open or document_tree. Property values: strings, numbers, booleans; UDim is { scale, offset }, "
	"Vector2 { x, y }, Vector3 { x, y, z }, Color { r, g, b, a } with each part from 0 to 1, and UDim2 { x = UDim, y = UDim }; widget_describe_type lists the properties of a type. "
	"A layout is a .regui file (the editor's own format); JsonGui .gui and GuiInterface .layout files are converted when opened and can be exported with document_export. "
	"view_screenshot shows what the canvas looks like. lua_run runs Lua in the editor and log_read reads its log. "
	"The user works in the editor at the same time, so prefer small changes, and note that selection_* and widget_create change what the user has selected.";

std::string editor::McpServer::toToolName(const std::string& operationName) {
	std::string name = operationName;
	std::replace(name.begin(), name.end(), '.', '_');
	return name;
}

std::string editor::McpServer::encodeBase64(const std::string& data) {
	static constexpr const char* ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

	std::string encoded;
	encoded.reserve((data.size() + 2) / 3 * 4);

	size_t index = 0;
	while (index + 2 < data.size()) {
		const unsigned value = (static_cast<unsigned char>(data[index]) << 16) | (static_cast<unsigned char>(data[index + 1]) << 8) | static_cast<unsigned char>(data[index + 2]);
		encoded += ALPHABET[(value >> 18) & 63];
		encoded += ALPHABET[(value >> 12) & 63];
		encoded += ALPHABET[(value >> 6) & 63];
		encoded += ALPHABET[value & 63];
		index += 3;
	}

	if (index + 1 == data.size()) {
		const unsigned value = static_cast<unsigned char>(data[index]) << 16;
		encoded += ALPHABET[(value >> 18) & 63];
		encoded += ALPHABET[(value >> 12) & 63];
		encoded += "==";
	} else if (index + 2 == data.size()) {
		const unsigned value = (static_cast<unsigned char>(data[index]) << 16) | (static_cast<unsigned char>(data[index + 1]) << 8);
		encoded += ALPHABET[(value >> 18) & 63];
		encoded += ALPHABET[(value >> 12) & 63];
		encoded += ALPHABET[(value >> 6) & 63];
		encoded += '=';
	}

	return encoded;
}

JSONValue editor::McpServer::makeError(const JSONValue& id, int code, const std::string& message) {
	JSONObject error;
	error["code"] = JSONValue(code);
	error["message"] = JSONValue(message);

	JSONObject response;
	response["jsonrpc"] = JSONValue("2.0");
	response["id"] = id.isType(base::JSONType::None) ? JSONValue(nullptr) : id;
	response["error"] = JSONValue(std::move(error));
	return JSONValue(std::move(response));
}

std::string editor::McpServer::dumpResponse(const JSONValue& response) {
	std::string text = response.dump();

	const base::JSONObject* object = response.get<base::JSONObject>();
	if (object && object->contains("id") && (*object)["id"].isType(base::JSONType::Null))
		text.insert(1, "\"id\":null,");

	return text;
}

platform::HttpResponse editor::McpServer::makeJsonResponse(const JSONValue& value) {
	platform::HttpResponse response;
	response.body = dumpResponse(value);
	return response;
}

// "localhost:8765", "127.0.0.1:8765" and "[::1]:8765" are this machine. A page on the web that points its own name at 127.0.0.1 is not.
bool editor::McpServer::isLocalHost(const std::string& hostHeader) {
	std::string host = hostHeader;
	if (host.starts_with("[")) {
		const size_t end = host.find(']');
		host = end == std::string::npos ? host : host.substr(0, end + 1);
	} else {
		host = host.substr(0, host.find(':'));
	}

	std::transform(host.begin(), host.end(), host.begin(), [](unsigned char character) -> char { return static_cast<char>(std::tolower(character)); });
	return host == "localhost" || host == "127.0.0.1" || host == "[::1]";
}

editor::McpServer::McpServer(scripting::ApiRegistry& api) : api_(api), server_([this](const platform::HttpRequest& request) -> platform::HttpResponse { return this->handleHttp(request); }) {}

std::string editor::McpServer::getUrl() const {
	return std::format("http://127.0.0.1:{}{}", this->server_.getPort(), ENDPOINT);
}

bool editor::McpServer::start(uint16_t port) {
	this->toolNames_.clear();
	for (const scripting::ApiOperation& operation : this->api_.getAll()) {
		if (!operation.isNative())
			this->toolNames_[toToolName(operation.name)] = operation.name;
	}

	{
		std::lock_guard<std::mutex> lock(this->mutex_);
		this->isStopping_ = false;
	}

	if (!this->server_.start(port))
		return false;

	LOG_INFO(CATEGORY_MCP, "The MCP server listens on {} with {} tools.", this->getUrl(), this->toolNames_.size());
	return true;
}

void editor::McpServer::stop() {
	// The threads that wait for an answer must be let go before the server can wait for them.
	{
		std::lock_guard<std::mutex> lock(this->mutex_);
		this->isStopping_ = true;

		for (const std::shared_ptr<PendingRequest>& pending : this->queue_) {
			platform::HttpResponse response = makeJsonResponse(makeError(JSONValue(nullptr), -32000, "The editor is closing."));
			pending->response.set_value(std::move(response));
		}

		this->queue_.clear();
	}

	this->server_.stop();

	while (!this->sessions_.empty()) {
		const std::string id = this->sessions_.begin()->first;
		this->endSession(id);
	}
}

platform::HttpResponse editor::McpServer::handleHttp(const platform::HttpRequest& request) {
	platform::HttpResponse response;
	response.contentType = "text/plain";

	const std::string path = request.target.substr(0, request.target.find('?'));
	if (path != ENDPOINT) {
		response.status = 404;
		response.body = std::format("The MCP endpoint is {}.", ENDPOINT);
		return response;
	}

	// Only this machine, and not a web page that merely points at it.
	const std::string origin = request.getHeader("origin");
	const size_t schemeEnd = origin.find("://");
	if (!isLocalHost(request.getHeader("host")) || (!origin.empty() && !isLocalHost(schemeEnd == std::string::npos ? origin : origin.substr(schemeEnd + 3)))) {
		response.status = 403;
		response.body = "Only requests to localhost are served.";
		return response;
	}

	if (request.method != "POST" && request.method != "DELETE") {
		response.status = 405;
		response.headers.emplace_back("Allow", "POST, DELETE");
		response.body = "Send JSON-RPC messages with POST.";
		return response;
	}

	auto pending = std::make_shared<PendingRequest>();
	pending->body = request.body;
	pending->sessionId = request.getHeader("mcp-session-id");
	pending->isSessionEnd = request.method == "DELETE";
	std::future<platform::HttpResponse> answer = pending->response.get_future();

	{
		std::lock_guard<std::mutex> lock(this->mutex_);
		if (this->isStopping_) {
			response.status = 503;
			response.body = "The editor is closing.";
			return response;
		}

		this->queue_.push_back(pending);
	}

	if (answer.wait_for(REQUEST_TIMEOUT) != std::future_status::ready) {
		std::lock_guard<std::mutex> lock(this->mutex_);
		pending->isAbandoned = true;
		return makeJsonResponse(makeError(JSONValue(nullptr), -32000, "The editor did not answer in time. Is it showing a dialog?"));
	}

	return answer.get();
}

void editor::McpServer::startSession(const std::string& previousSessionId, const JSONValue& initializeMessage) {
	// A client that asks to begin again with the same id has left the old session.
	this->endSession(previousSessionId);

	const JSONValue& info = initializeMessage["params"]["clientInfo"];
	std::string name = info["title"].getOr(std::string());
	if (name.empty())
		name = info["name"].getOr(std::string());

	const std::string version = info["version"].getOr(std::string());
	if (name.empty())
		name = "An MCP client";
	else if (!version.empty())
		name += " " + version;

	this->newSessionId_ = base::Uuid::generateRandom().toString();
	this->sessions_[this->newSessionId_] = Session{ name, std::chrono::steady_clock::now() };

	LOG_INFO(CATEGORY_MCP, "{} connected.", name);
	this->onClientConnected.emit(name);
}

void editor::McpServer::touchSession(const std::string& sessionId) {
	const auto found = this->sessions_.find(sessionId);
	if (found != this->sessions_.end()) {
		found->second.lastActivity = std::chrono::steady_clock::now();
		return;
	}

	// A client that never says hello, or one the editor stopped counting, is back.
	const std::string name = "An MCP client";
	this->sessions_[sessionId] = Session{ name, std::chrono::steady_clock::now() };

	LOG_INFO(CATEGORY_MCP, "{} connected.", name);
	this->onClientConnected.emit(name);
}

void editor::McpServer::endSession(const std::string& sessionId) {
	const auto found = this->sessions_.find(sessionId);
	if (found == this->sessions_.end())
		return;

	const std::string name = found->second.name;
	this->sessions_.erase(found);

	LOG_INFO(CATEGORY_MCP, "{} disconnected.", name);
	this->onClientDisconnected.emit(name);
}

void editor::McpServer::expireSessions() {
	const auto now = std::chrono::steady_clock::now();

	std::vector<std::string> expired;
	for (const auto& [id, session] : this->sessions_) {
		if (now - session.lastActivity > SESSION_IDLE_TIMEOUT)
			expired.push_back(id);
	}

	for (const std::string& id : expired)
		this->endSession(id);
}

void editor::McpServer::pump() {
	this->expireSessions();

	// A tool that runs a nested event loop (a progress dialog) lets the heartbeat come back here; the next request waits until this one is done.
	if (this->isPumping_)
		return;

	this->isPumping_ = true;
	for (size_t handled = 0; handled < MAX_REQUESTS_PER_PUMP; ++handled) {
		std::shared_ptr<PendingRequest> pending;
		{
			std::lock_guard<std::mutex> lock(this->mutex_);
			if (this->queue_.empty())
				break;

			pending = std::move(this->queue_.front());
			this->queue_.pop_front();

			if (pending->isAbandoned)
				continue;
		}

		base::Automation::mark();
		if (pending->isSessionEnd) {
			this->endSession(pending->sessionId);
			pending->response.set_value(platform::HttpResponse{});
		} else {
			pending->response.set_value(this->processBody(pending->body, pending->sessionId));
		}
	}

	this->isPumping_ = false;
}

platform::HttpResponse editor::McpServer::processBody(const std::string& body, const std::string& sessionId) {
	JSONValue message;
	const base::JSONParserResult parsed = JSONValue::parse(body, message);
	if (!parsed)
		return makeJsonResponse(makeError(JSONValue(nullptr), -32700, "The body is not valid JSON: " + parsed.createErrorMessage()));

	const JSONValue& first = message.isType(base::JSONType::Array) ? message[0] : message;
	this->newSessionId_.clear();
	if (first["method"].getOr(std::string()) == "initialize")
		this->startSession(sessionId, first);
	else
		this->touchSession(sessionId);

	platform::HttpResponse response = this->answerMessage(message);
	if (!this->newSessionId_.empty())
		response.headers.emplace_back("Mcp-Session-Id", this->newSessionId_);

	return response;
}

platform::HttpResponse editor::McpServer::answerMessage(const JSONValue& message) {
	if (const JSONArray* batch = message.get<JSONArray>()) {
		JSONArray responses;
		for (const JSONValue& entry : *batch) {
			if (std::optional<JSONValue> reply = this->processMessage(entry))
				responses.push_back(std::move(*reply));
		}

		if (responses.empty()) {
			platform::HttpResponse accepted;
			accepted.status = 202;
			return accepted;
		}

		return makeJsonResponse(JSONValue(std::move(responses)));
	}

	std::optional<JSONValue> reply = this->processMessage(message);
	if (!reply) {
		platform::HttpResponse accepted;
		accepted.status = 202;
		return accepted;
	}

	return makeJsonResponse(*reply);
}

std::optional<JSONValue> editor::McpServer::processMessage(const JSONValue& message) {
	const std::string* method = message["method"].get<std::string>();
	const JSONValue& id = message["id"];
	const bool hasId = !id.isType(base::JSONType::None);

	// A reply to something we asked, or a notification: nothing to answer.
	if (!method || !hasId)
		return std::nullopt;

	JSONObject result;
	if (*method == "initialize") {
		const std::string requested = message["params"]["protocolVersion"].getOr(std::string());
		const bool isKnown = requested == "2025-06-18" || requested == "2025-03-26" || requested == "2024-11-05";

		JSONObject tools;
		tools["listChanged"] = JSONValue(false);
		JSONObject capabilities;
		capabilities["tools"] = JSONValue(std::move(tools));

		JSONObject server;
		server["name"] = JSONValue(SERVER_NAME);
		server["title"] = JSONValue(SERVER_TITLE);
		server["version"] = JSONValue(scripting::EDITOR_VERSION);

		result["protocolVersion"] = JSONValue(isKnown ? requested : std::string(LATEST_PROTOCOL_VERSION));
		result["capabilities"] = JSONValue(std::move(capabilities));
		result["serverInfo"] = JSONValue(std::move(server));
		result["instructions"] = JSONValue(INSTRUCTIONS);
	} else if (*method == "ping") {
		// An empty result.
	} else if (*method == "tools/list") {
		result["tools"] = this->makeToolList();
	} else if (*method == "tools/call") {
		JSONValue called = this->callTool(message["params"]);
		if (const JSONObject* object = called.get<JSONObject>())
			result = *object;
	} else {
		return makeError(id, -32601, std::format("The method '{}' is not supported.", *method));
	}

	JSONObject response;
	response["jsonrpc"] = JSONValue("2.0");
	response["id"] = id;
	response["result"] = JSONValue(std::move(result));
	return JSONValue(std::move(response));
}

JSONValue editor::McpServer::makeToolSchema(const scripting::ApiOperation& operation) const {
	JSONObject properties;
	JSONArray required;

	for (const scripting::ApiParam& param : operation.params) {
		JSONObject property;
		if (param.type != "any")
			property["type"] = JSONValue(param.type);

		if (param.type == "array")
			property["items"] = JSONValue(JSONObject());

		std::string description = param.description;
		if (!param.isRequired)
			description += " (optional)";

		property["description"] = JSONValue(description);

		if (!param.allowed.empty()) {
			JSONArray values;
			for (const std::string& allowed : param.allowed)
				values.push_back(JSONValue(allowed));

			property["enum"] = JSONValue(std::move(values));
		}

		properties[param.name] = JSONValue(std::move(property));
		if (param.isRequired)
			required.push_back(JSONValue(param.name));
	}

	JSONObject schema;
	schema["type"] = JSONValue("object");
	schema["properties"] = JSONValue(std::move(properties));
	if (!required.empty())
		schema["required"] = JSONValue(std::move(required));

	return JSONValue(std::move(schema));
}

JSONValue editor::McpServer::makeToolList() const {
	JSONArray tools;
	for (const scripting::ApiOperation& operation : this->api_.getAll()) {
		if (operation.isNative())
			continue;

		std::string description = operation.description;
		if (!operation.returns.empty())
			description += std::format(" Returns {}{}{}.", operation.returns, operation.returnsDescription.empty() ? "" : ": ", operation.returnsDescription);

		JSONObject annotations;
		annotations["readOnlyHint"] = JSONValue(operation.isReadOnly);
		annotations["destructiveHint"] = JSONValue(operation.isDestructive);
		annotations["openWorldHint"] = JSONValue(false);

		JSONObject tool;
		tool["name"] = JSONValue(toToolName(operation.name));
		tool["description"] = JSONValue(description);
		tool["inputSchema"] = this->makeToolSchema(operation);
		tool["annotations"] = JSONValue(std::move(annotations));
		tools.push_back(JSONValue(std::move(tool)));
	}

	return JSONValue(std::move(tools));
}

JSONValue editor::McpServer::callTool(const JSONValue& params) {
	const std::string toolName = params["name"].getOr(std::string());
	const auto name = this->toolNames_.find(toolName);
	const scripting::ApiOperation* operation = name == this->toolNames_.end() ? nullptr : this->api_.find(name->second);

	scripting::ApiResult result;
	if (!operation)
		result = scripting::ApiResult::fail(std::format("There is no tool '{}'.", toolName));
	else
		result = this->api_.invoke(*operation, params["arguments"]);

	if (operation)
		LOG_INFO(CATEGORY_MCP, "{}{}", operation->name, result.isOk() ? "" : std::format(" failed: {}", result.error));

	JSONArray content;
	const auto addText = [&content](const std::string& text) -> void {
		JSONObject entry;
		entry["type"] = JSONValue("text");
		entry["text"] = JSONValue(text);
		content.push_back(JSONValue(std::move(entry)));
	};

	if (!result.isOk()) {
		addText(result.error);
	} else {
		if (const std::string* text = result.value.get<std::string>())
			addText(*text);
		else if (!result.value.isType(base::JSONType::None) && !result.value.isType(base::JSONType::Null))
			addText(result.value.dump());
		else if (result.images.empty())
			addText("OK");

		for (const scripting::ApiImage& image : result.images) {
			JSONObject entry;
			entry["type"] = JSONValue("image");
			entry["data"] = JSONValue(encodeBase64(image.data));
			entry["mimeType"] = JSONValue(image.mimeType);
			content.push_back(JSONValue(std::move(entry)));
		}
	}

	JSONObject reply;
	reply["content"] = JSONValue(std::move(content));
	reply["isError"] = JSONValue(!result.isOk());
	return JSONValue(std::move(reply));
}
