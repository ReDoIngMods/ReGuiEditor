#include "CommandRegistry.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <string_view>
#include <utility>

void editor::CommandRegistry::add(Command command) {
	if (this->find(command.id)) {
		LOG_ERROR(CATEGORY_UI, "The command '{}' is already registered.", command.id);
		return;
	}

	this->commands_.push_back(std::move(command));
}

const editor::Command* editor::CommandRegistry::find(std::string_view id) const {
	for (const Command& command : this->commands_) {
		if (command.id == id)
			return &command;
	}

	return nullptr;
}

std::vector<std::string> editor::CommandRegistry::getDefaultShortcuts(std::string_view id) const {
	const Command* command = this->find(id);
	return command ? command->shortcuts : std::vector<std::string>{};
}

std::vector<std::string> editor::CommandRegistry::getShortcuts(std::string_view id) const {
	const auto custom = this->overrides_.find(std::string(id));
	return custom != this->overrides_.end() ? custom->second : this->getDefaultShortcuts(id);
}

void editor::CommandRegistry::setShortcuts(std::string_view id, std::vector<std::string> shortcuts) {
	if (shortcuts == this->getDefaultShortcuts(id))
		this->overrides_.erase(std::string(id));
	else
		this->overrides_[std::string(id)] = std::move(shortcuts);

	this->onShortcutsChanged.emit();
}

void editor::CommandRegistry::resetShortcuts(std::string_view id) {
	this->overrides_.erase(std::string(id));
	this->onShortcutsChanged.emit();
}

void editor::CommandRegistry::loadOverrides(std::unordered_map<std::string, std::vector<std::string>> overrides) {
	this->overrides_ = std::move(overrides);
	this->onShortcutsChanged.emit();
}
