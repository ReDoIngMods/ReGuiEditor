#include "HttpServer.hpp"

#include <WinSock2.h>
#include <WS2tcpip.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <string>
#include <string_view>

#pragma comment(lib, "ws2_32.lib")

std::string platform::HttpRequest::getHeader(const std::string& name) const {
	const auto found = this->headers.find(name);
	return found == this->headers.end() ? std::string() : found->second;
}

const char* platform::HttpServer::getReason(int status) {
	switch (status) {
	case 200: return "OK";
	case 202: return "Accepted";
	case 204: return "No Content";
	case 400: return "Bad Request";
	case 403: return "Forbidden";
	case 404: return "Not Found";
	case 405: return "Method Not Allowed";
	case 408: return "Request Timeout";
	case 411: return "Length Required";
	case 413: return "Payload Too Large";
	case 431: return "Request Header Fields Too Large";
	case 500: return "Internal Server Error";
	case 501: return "Not Implemented";
	default: return "OK";
	}
}

bool platform::HttpServer::sendAll(uintptr_t socket, const std::string& data) {
	size_t sent = 0;
	while (sent < data.size()) {
		const int count = ::send(static_cast<SOCKET>(socket), data.data() + sent, static_cast<int>(std::min<size_t>(data.size() - sent, 1 << 20)), 0);
		if (count <= 0)
			return false;

		sent += static_cast<size_t>(count);
	}

	return true;
}

bool platform::HttpServer::readRequest(uintptr_t socket, std::string& buffer, HttpRequest& request, int& status) {
	status = 0;

	char chunk[8192];
	size_t headerEnd = std::string::npos;
	while ((headerEnd = buffer.find("\r\n\r\n")) == std::string::npos) {
		if (buffer.size() > MAX_HEADER_BYTES) {
			status = 431;
			return false;
		}

		const int count = ::recv(static_cast<SOCKET>(socket), chunk, sizeof(chunk), 0);
		if (count <= 0)
			return false;

		buffer.append(chunk, static_cast<size_t>(count));
	}

	const std::string_view head(buffer.data(), headerEnd);
	size_t lineEnd = head.find("\r\n");
	const std::string_view requestLine = head.substr(0, lineEnd);

	const size_t firstSpace = requestLine.find(' ');
	const size_t secondSpace = firstSpace == std::string_view::npos ? std::string_view::npos : requestLine.find(' ', firstSpace + 1);
	if (secondSpace == std::string_view::npos) {
		status = 400;
		return false;
	}

	request = HttpRequest();
	request.method = std::string(requestLine.substr(0, firstSpace));
	request.target = std::string(requestLine.substr(firstSpace + 1, secondSpace - firstSpace - 1));

	while (lineEnd != std::string_view::npos) {
		const size_t start = lineEnd + 2;
		lineEnd = head.find("\r\n", start);

		const std::string_view line = head.substr(start, lineEnd == std::string_view::npos ? std::string_view::npos : lineEnd - start);
		const size_t colon = line.find(':');
		if (colon == std::string_view::npos)
			continue;

		std::string name(line.substr(0, colon));
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char character) -> char { return static_cast<char>(std::tolower(character)); });

		std::string_view value = line.substr(colon + 1);
		while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
			value.remove_prefix(1);
		while (!value.empty() && (value.back() == ' ' || value.back() == '\t'))
			value.remove_suffix(1);

		request.headers[name] = std::string(value);
	}

	if (request.headers.contains("transfer-encoding")) {
		status = 501;
		return false;
	}

	size_t contentLength = 0;
	if (const auto found = request.headers.find("content-length"); found != request.headers.end()) {
		const std::string& text = found->second;
		const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), contentLength);
		if (error != std::errc() || end != text.data() + text.size()) {
			status = 400;
			return false;
		}
	}

	if (contentLength > MAX_BODY_BYTES) {
		status = 413;
		return false;
	}

	const size_t bodyStart = headerEnd + 4;
	while (buffer.size() < bodyStart + contentLength) {
		const int count = ::recv(static_cast<SOCKET>(socket), chunk, sizeof(chunk), 0);
		if (count <= 0)
			return false;

		buffer.append(chunk, static_cast<size_t>(count));
	}

	request.body = buffer.substr(bodyStart, contentLength);
	buffer.erase(0, bodyStart + contentLength);
	return true;
}

void platform::HttpServer::serve(uintptr_t socket) {
	const DWORD timeout = IDLE_TIMEOUT_MILLISECONDS;
	::setsockopt(static_cast<SOCKET>(socket), SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));

	std::string buffer;
	while (this->isRunning_.load()) {
		HttpRequest request;
		int failure = 0;
		if (!readRequest(socket, buffer, request, failure)) {
			if (failure != 0) {
				const std::string reason = getReason(failure);
				(void)sendAll(socket, "HTTP/1.1 " + std::to_string(failure) + " " + reason + "\r\nContent-Type: text/plain\r\nContent-Length: " + std::to_string(reason.size()) + "\r\nConnection: close\r\n\r\n" + reason);
			}

			break;
		}

		{
			std::lock_guard<std::mutex> lock(this->mutex_);
			this->connections_[socket] = true;
		}

		const HttpResponse response = this->handler_(request);
		const bool close = request.getHeader("connection") == "close" || !this->isRunning_.load();

		std::string text = "HTTP/1.1 " + std::to_string(response.status) + " " + getReason(response.status) + "\r\n";
		if (response.status != 204 && response.status != 202)
			text += "Content-Type: " + response.contentType + "\r\n";

		for (const auto& [name, value] : response.headers)
			text += name + ": " + value + "\r\n";

		text += "Content-Length: " + std::to_string(response.body.size()) + "\r\n";
		text += close ? "Connection: close\r\n\r\n" : "Connection: keep-alive\r\n\r\n";
		text += response.body;

		const bool isSent = sendAll(socket, text);

		{
			std::lock_guard<std::mutex> lock(this->mutex_);
			this->connections_[socket] = false;
		}

		if (!isSent || close)
			break;
	}

	{
		std::lock_guard<std::mutex> lock(this->mutex_);
		this->connections_.erase(socket);
		::closesocket(static_cast<SOCKET>(socket));
		--this->activeThreads_;
		this->connectionsDone_.notify_all();
	}
}

void platform::HttpServer::acceptLoop() {
	while (this->isRunning_.load()) {
		const SOCKET client = ::accept(static_cast<SOCKET>(this->listenSocket_), nullptr, nullptr);
		if (client == INVALID_SOCKET)
			break;

		{
			std::lock_guard<std::mutex> lock(this->mutex_);
			if (!this->isRunning_.load()) {
				::closesocket(client);
				break;
			}

			this->connections_[client] = false;
			++this->activeThreads_;
		}

		std::thread([this, client]() -> void { this->serve(client); }).detach();
	}
}

bool platform::HttpServer::start(uint16_t port) {
	if (this->isRunning_.load())
		return true;

	WSADATA data;
	if (::WSAStartup(MAKEWORD(2, 2), &data) != 0) {
		this->error_ = "WSAStartup failed.";
		return false;
	}

	const SOCKET listener = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (listener == INVALID_SOCKET) {
		this->error_ = "The socket could not be created.";
		::WSACleanup();
		return false;
	}

	// Nobody else may take the port from us, and nothing but this machine may connect.
	const int exclusive = 1;
	::setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));

	sockaddr_in address = {};
	address.sin_family = AF_INET;
	address.sin_port = htons(port);
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

	if (::bind(listener, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 || ::listen(listener, SOMAXCONN) != 0) {
		this->error_ = "Port " + std::to_string(port) + " cannot be used (error " + std::to_string(::WSAGetLastError()) + ").";
		::closesocket(listener);
		::WSACleanup();
		return false;
	}

	int length = sizeof(address);
	if (::getsockname(listener, reinterpret_cast<sockaddr*>(&address), &length) == 0)
		this->port_ = ntohs(address.sin_port);

	this->listenSocket_ = listener;
	this->isRunning_.store(true);
	this->acceptThread_ = std::thread([this]() -> void { this->acceptLoop(); });
	return true;
}

void platform::HttpServer::stop() {
	if (!this->isRunning_.exchange(false))
		return;

	::closesocket(static_cast<SOCKET>(this->listenSocket_));
	if (this->acceptThread_.joinable())
		this->acceptThread_.join();

	{
		std::unique_lock<std::mutex> lock(this->mutex_);
		// A connection that is in the middle of a request finishes it, answers, and ends; the others wait for a request that never comes.
		for (const auto& [connection, isBusy] : this->connections_) {
			if (!isBusy)
				::shutdown(static_cast<SOCKET>(connection), SD_BOTH);
		}

		this->connectionsDone_.wait(lock, [this]() -> bool { return this->activeThreads_ == 0; });
	}

	::WSACleanup();
}
