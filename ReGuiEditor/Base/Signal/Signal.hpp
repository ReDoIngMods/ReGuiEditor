#pragma once
#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

namespace base {
	// Minimal single-threaded signal. Slots live as long as the signal; there is no disconnect.
	template <typename... Arguments>
	class Signal {
		std::vector<std::function<void(Arguments...)>> slots_;
	public:
		void connect(std::function<void(Arguments...)> slot) {
			this->slots_.push_back(std::move(slot));
		}

		// Iterates by index, so a slot may connect further slots while the signal is emitting.
		void emit(Arguments... arguments) {
			for (size_t index = 0; index < this->slots_.size(); ++index)
				this->slots_[index](arguments...);
		}
	};
}
