#pragma once
#include <Base/Json/JSONValue.hpp>
#include <Base/Signal/Signal.hpp>

#include <Platform/Net/HttpServer.hpp>

#include <chrono>
#include <cstdint>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace scripting {
	class ApiRegistry;
	struct ApiOperation;
}

namespace editor {
	// A Model Context Protocol server (streamable HTTP, JSON replies) that offers every operation of the API registry as a tool.
	// It listens on the loopback address only. Requests arrive on the server's threads and wait in a queue; pump() runs them
	// on the thread of the editor, so the tools never touch the editor from anywhere else.
	class McpServer final {
		static constexpr const char* ENDPOINT = "/mcp";
		static constexpr const char* LATEST_PROTOCOL_VERSION = "2025-06-18";
		static constexpr std::chrono::seconds REQUEST_TIMEOUT{ 120 };
		static constexpr size_t MAX_REQUESTS_PER_PUMP = 8;
		// HTTP has no connection to watch, so a client that has not asked for this long is taken to be gone.
		static constexpr std::chrono::seconds SESSION_IDLE_TIMEOUT{ 300 };

		struct Session {
			std::string name;
			std::chrono::steady_clock::time_point lastActivity;
		};

		struct PendingRequest {
			std::string body;
			std::string sessionId;     // From the Mcp-Session-Id header; empty when the client sent none
			bool isSessionEnd = false; // A DELETE: the client says it is done
			std::promise<platform::HttpResponse> response;
			bool isAbandoned = false; // The waiting thread gave up; the work is skipped.
		};

		scripting::ApiRegistry& api_;
		platform::HttpServer server_;

		std::mutex mutex_;
		std::deque<std::shared_ptr<PendingRequest>> queue_;
		bool isStopping_ = false;
		bool isPumping_ = false; // Only the editor's thread touches it.

		// Tool name (the operation's name with '_' for '.') -> operation name
		std::unordered_map<std::string, std::string> toolNames_;

		// The clients that are talking to the server, by session id. Only the editor's thread touches them.
		std::unordered_map<std::string, Session> sessions_;
		std::string newSessionId_;

		[[nodiscard]] static std::string toToolName(const std::string& operationName);
		[[nodiscard]] static std::string encodeBase64(const std::string& data);
		[[nodiscard]] static base::JSONValue makeError(const base::JSONValue& id, int code, const std::string& message);
		// The text of a JSON-RPC response. The dumper leaves out null members, but a reply to a request without a usable id must say "id":null.
		[[nodiscard]] static std::string dumpResponse(const base::JSONValue& response);
		[[nodiscard]] static platform::HttpResponse makeJsonResponse(const base::JSONValue& value);
		[[nodiscard]] static bool isLocalHost(const std::string& hostHeader);

		[[nodiscard]] platform::HttpResponse handleHttp(const platform::HttpRequest& request);
		// On the editor's thread.
		[[nodiscard]] platform::HttpResponse processBody(const std::string& body, const std::string& sessionId);
		[[nodiscard]] platform::HttpResponse answerMessage(const base::JSONValue& message);
		void startSession(const std::string& previousSessionId, const base::JSONValue& initializeMessage);
		void touchSession(const std::string& sessionId);
		void endSession(const std::string& sessionId);
		void expireSessions();
		[[nodiscard]] std::optional<base::JSONValue> processMessage(const base::JSONValue& message);
		[[nodiscard]] base::JSONValue makeToolList() const;
		[[nodiscard]] base::JSONValue makeToolSchema(const scripting::ApiOperation& operation) const;
		[[nodiscard]] base::JSONValue callTool(const base::JSONValue& params);
	public:
		base::Signal<std::string> onClientConnected;    // The name of the client, on the editor's thread.
		base::Signal<std::string> onClientDisconnected; // It said goodbye, was not heard from for a while, or the server stopped.

		explicit McpServer(scripting::ApiRegistry& api);
		~McpServer() {
			this->sessions_.clear(); // Nobody is told at shutdown.
			this->stop();
		}

		McpServer(const McpServer&) = delete;
		McpServer& operator=(const McpServer&) = delete;

		[[nodiscard]] bool start(uint16_t port);
		void stop();

		// Runs the waiting requests. Call it from the editor's thread, often.
		void pump();

		[[nodiscard]] bool isRunning() const { return this->server_.isRunning(); }
		[[nodiscard]] uint16_t getPort() const { return this->server_.getPort(); }
		[[nodiscard]] const std::string& getError() const { return this->server_.getError(); }
		[[nodiscard]] std::string getUrl() const;
	};
}
