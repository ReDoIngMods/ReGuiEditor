#pragma once
#include <functional>
#include <string_view>

namespace base {
	// Receives short progress texts while a subsystem starts up. May be empty.
	using StatusSink = std::function<void(std::string_view)>;
}
