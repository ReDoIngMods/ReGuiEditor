#pragma once
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace platform {
	struct HttpRequest {
		std::string method;
		std::string target;
		std::unordered_map<std::string, std::string> headers; // The names are lower case.
		std::string body;

		[[nodiscard]] std::string getHeader(const std::string& name) const;
	};

	struct HttpResponse {
		int status = 200;
		std::string contentType = "application/json";
		std::string body;
		std::vector<std::pair<std::string, std::string>> headers;
	};

	// A small HTTP/1.1 server that listens on the loopback address only. Every connection is served on a thread of its own, so the handler
	// runs on those threads.
	class HttpServer final {
		static constexpr size_t MAX_HEADER_BYTES = 64 * 1024;
		static constexpr size_t MAX_BODY_BYTES = 32 * 1024 * 1024;
		static constexpr int IDLE_TIMEOUT_MILLISECONDS = 60 * 1000;

	public:
		using Handler = std::function<HttpResponse(const HttpRequest&)>;

	private:
		Handler handler_;

		uintptr_t listenSocket_ = 0;
		std::thread acceptThread_;
		std::atomic<bool> isRunning_ = false;
		uint16_t port_ = 0;
		std::string error_;

		std::mutex mutex_;
		std::condition_variable connectionsDone_;
		std::unordered_map<uintptr_t, bool> connections_; // The connection and whether it is in the middle of a request
		size_t activeThreads_ = 0;

		[[nodiscard]] static const char* getReason(int status);
		[[nodiscard]] static bool sendAll(uintptr_t socket, const std::string& data);
		// Reads one request; false when the peer closed or sent something unusable, and `status` then says what to answer (0: nothing).
		[[nodiscard]] static bool readRequest(uintptr_t socket, std::string& buffer, HttpRequest& request, int& status);

		void acceptLoop();
		void serve(uintptr_t socket);
	public:
		explicit HttpServer(Handler handler) : handler_(std::move(handler)) {}
		~HttpServer() { this->stop(); }

		HttpServer(const HttpServer&) = delete;
		HttpServer& operator=(const HttpServer&) = delete;

		// Port 0 lets the system pick one. False if the port cannot be used; getError() says why.
		[[nodiscard]] bool start(uint16_t port);
		void stop();

		[[nodiscard]] bool isRunning() const { return this->isRunning_.load(); }
		[[nodiscard]] uint16_t getPort() const { return this->port_; }
		[[nodiscard]] const std::string& getError() const { return this->error_; }
	};
}
