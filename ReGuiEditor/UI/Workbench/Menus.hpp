#pragma once
#include <string>
#include <string_view>
#include <unordered_map>

class QAction;
class QWidget;

namespace editor {
	struct Command;
	class CommandRegistry;
}

namespace ui {
	// Turns registry commands into QActions. One action per command, shared by every menu and toolbar,
	// so the shortcut, the enabled state and the check mark are the same everywhere.
	class Menus {
		editor::CommandRegistry& registry_;
		QWidget* host_;

		std::unordered_map<std::string, QAction*> actions_;

		void refreshAction(const std::string& id, QAction* action) const;
		void applyShortcuts(const std::string& id, QAction* action) const;
	public:
		// `host` owns the actions and receives their shortcuts.
		Menus(editor::CommandRegistry& registry, QWidget* host);

		Menus(const Menus&) = delete;
		Menus& operator=(const Menus&) = delete;

		[[nodiscard]] QAction* actionFor(const editor::Command& command);

		// Null if no command has that id.
		[[nodiscard]] QAction* actionFor(std::string_view id);

		// Re-reads enabled and checked states of every action made so far.
		void refresh();
	};
}
