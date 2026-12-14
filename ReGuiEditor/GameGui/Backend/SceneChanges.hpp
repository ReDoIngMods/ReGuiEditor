#pragma once
#include <atomic>
#include <cstdint>

namespace gamegui {
	// Counts what changes the drawn GUI: a vertex buffer written or released, a texture written, a render texture or a 3D preview drawn.
	// The GUI looks the same as long as the number is the same, so the editor only presents a frame when it moves.
	class SceneChanges final {
		inline static std::atomic<uint64_t> count_ = 0;
	public:
		SceneChanges() = delete;

		static void mark() { ++count_; }
		[[nodiscard]] static uint64_t get() { return count_.load(); }
	};
}
