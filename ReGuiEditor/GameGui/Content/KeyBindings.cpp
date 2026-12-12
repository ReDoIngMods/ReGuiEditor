#include "KeyBindings.hpp"

#include <Base/Json/JSONFwd.hpp>

#include <Platform/FileSystem/FileSystem.hpp>

#include <format>
#include <string>

// The numbers of the keys are those of Windows.
constexpr int KEY_BACKSPACE = 8;
constexpr int KEY_TAB = 9;
constexpr int KEY_ENTER = 13;
constexpr int KEY_SHIFT = 16;
constexpr int KEY_CONTROL = 17;
constexpr int KEY_ALT = 18;
constexpr int KEY_ESCAPE = 27;
constexpr int KEY_SPACE = 32;
constexpr int KEY_LEFT = 37;
constexpr int KEY_UP = 38;
constexpr int KEY_RIGHT = 39;
constexpr int KEY_DOWN = 40;
constexpr int KEY_ZERO = 48;
constexpr int KEY_NINE = 57;
constexpr int KEY_A = 65;
constexpr int KEY_Z = 90;
constexpr int KEY_F1 = 112;
constexpr int KEY_F12 = 123;

std::string gamegui::KeyBindings::describe(const base::JSONValue& key) {
	const int button = key["MB"].getOr(-1);
	if (button == 0) return "LMB";
	if (button == 1) return "RMB";
	if (button == 2) return "MMB";
	if (button > 2) return std::format("Mouse {}", button + 1);

	const int code = key["K"].getOr(-1);
	if ((code >= KEY_A && code <= KEY_Z) || (code >= KEY_ZERO && code <= KEY_NINE)) return std::string(1, static_cast<char>(code));
	if (code >= KEY_F1 && code <= KEY_F12) return std::format("F{}", code - KEY_F1 + 1);

	switch (code) {
	case KEY_BACKSPACE: return "Backspace";
	case KEY_TAB: return "Tab";
	case KEY_ENTER: return "Enter";
	case KEY_SHIFT: return "Shift";
	case KEY_CONTROL: return "Ctrl";
	case KEY_ALT: return "Alt";
	case KEY_ESCAPE: return "Esc";
	case KEY_SPACE: return "Space";
	case KEY_LEFT: return "Left";
	case KEY_UP: return "Up";
	case KEY_RIGHT: return "Right";
	case KEY_DOWN: return "Down";
	default: return {};
	}
}

std::string gamegui::KeyBindings::getName(const std::string& action) {
	if (!this->isLoaded_) {
		this->isLoaded_ = true;

		base::JSONValue root;
		if (this->fileSystem_.readJsonFile(PATH, root))
			this->bindings_ = root["KeyBinds"];
	}

	const std::string name = describe(this->bindings_[action][0]);
	return name.empty() ? action : name;
}
