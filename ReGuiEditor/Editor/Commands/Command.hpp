#pragma once
#include <functional>
#include <string>
#include <vector>

namespace editor {
	// One user action. Menus, shortcuts and toolbars are all built from these.
	struct Command {
		std::string id;                     // "edit.undo"
		std::string text;                   // "Undo"
		std::vector<std::string> shortcuts; // Portable key sequences, e.g. "Ctrl+Z"; the first one is shown in menus
		std::function<bool()> isEnabled;    // Empty = always enabled
		std::function<bool()> isChecked;    // Empty = not a checkable command
		std::function<void()> execute;
	};
}
