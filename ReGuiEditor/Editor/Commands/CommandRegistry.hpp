#pragma once
#include "Command.hpp"

#include <Base/Signal/Signal.hpp>

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace editor {
	class CommandRegistry {
		std::vector<Command> commands_;

		// What the user bound; a command that is not here uses the shortcuts it was registered with.
		std::unordered_map<std::string, std::vector<std::string>> overrides_;
	public:
		base::Signal<> onStateChanged; // Enabled or checked states may have changed; re-query them.
		base::Signal<> onShortcutsChanged; // A command's shortcuts changed; re-read them.

		// A duplicate id is logged and ignored.
		void add(Command command);

		[[nodiscard]] const Command* find(std::string_view id) const;
		[[nodiscard]] const std::vector<Command>& getAll() const { return this->commands_; }

		// The shortcuts in effect: the user's, or the ones the command came with. Portable text such as "Ctrl+Z".
		[[nodiscard]] std::vector<std::string> getShortcuts(std::string_view id) const;
		[[nodiscard]] std::vector<std::string> getDefaultShortcuts(std::string_view id) const;
		[[nodiscard]] bool isCustomized(std::string_view id) const { return this->overrides_.contains(std::string(id)); }

		// An empty list unbinds the command. Binding what the command already has clears the customisation.
		void setShortcuts(std::string_view id, std::vector<std::string> shortcuts);
		void resetShortcuts(std::string_view id);

		void loadOverrides(std::unordered_map<std::string, std::vector<std::string>> overrides);
		[[nodiscard]] const std::unordered_map<std::string, std::vector<std::string>>& getOverrides() const { return this->overrides_; }
	};
}
