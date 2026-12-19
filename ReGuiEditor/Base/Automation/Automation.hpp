#pragma once
#include <atomic>
#include <chrono>

namespace base {
	// Whether a program, the MCP server, is working the editor right now. A window that opens because of it must not take the focus from what the
	// user is doing in another program. The mark is set whenever a request is handled and lasts a little after it, for what the request starts.
	class Automation final {
		static constexpr std::chrono::milliseconds GRACE{ 2500 };

		static inline std::atomic<std::chrono::steady_clock::rep> lastTicks{ 0 };

		static std::chrono::steady_clock::rep now() { return std::chrono::steady_clock::now().time_since_epoch().count(); }
	public:
		Automation() = delete;

		static void mark() { lastTicks.store(now()); }

		[[nodiscard]] static bool isActive() {
			const std::chrono::steady_clock::rep last = lastTicks.load();
			return last != 0 && std::chrono::steady_clock::duration(now() - last) < GRACE;
		}
	};
}
