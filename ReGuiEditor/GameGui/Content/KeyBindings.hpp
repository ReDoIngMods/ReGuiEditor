#pragma once
#include <Base/Json/JSONValue.hpp>

#include <string>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	// The keys the player bound to the actions of the game, from the game's own keybinds.json.
	class KeyBindings {
		static constexpr const char* PATH = "$RGE_USER_DATA/keybinds.json";

		platform::FileSystem& fileSystem_;
		base::JSONValue bindings_;
		bool isLoaded_ = false;

		[[nodiscard]] static std::string describe(const base::JSONValue& key);
	public:
		explicit KeyBindings(platform::FileSystem& fileSystem) : fileSystem_(fileSystem) {}

		// The first key of the action as it is written on screen, or the name of the action if it has no key.
		[[nodiscard]] std::string getName(const std::string& action);
	};
}
