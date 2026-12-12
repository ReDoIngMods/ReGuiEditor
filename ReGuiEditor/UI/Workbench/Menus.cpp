#include "Menus.hpp"

#include <Editor/Commands/Command.hpp>
#include <Editor/Commands/CommandRegistry.hpp>

#include <QtCore/QList>
#include <QtCore/QString>
#include <QtGui/QAction>
#include <QtGui/QKeySequence>
#include <QtWidgets/QWidget>

#include <string>
#include <string_view>

ui::Menus::Menus(editor::CommandRegistry& registry, QWidget* host) : registry_(registry), host_(host) {
	registry.onStateChanged.connect([this]() -> void {
		this->refresh();
	});
	registry.onShortcutsChanged.connect([this]() -> void {
		for (const auto& [id, action] : this->actions_)
			this->applyShortcuts(id, action);
	});
}

void ui::Menus::applyShortcuts(const std::string& id, QAction* action) const {
	QList<QKeySequence> shortcuts;
	for (const std::string& shortcut : this->registry_.getShortcuts(id))
		shortcuts.push_back(QKeySequence::fromString(QString::fromStdString(shortcut), QKeySequence::PortableText));

	action->setShortcuts(shortcuts);
}

void ui::Menus::refreshAction(const std::string& id, QAction* action) const {
	const editor::Command* command = this->registry_.find(id);
	if (!command)
		return;

	action->setEnabled(!command->isEnabled || command->isEnabled());

	if (command->isChecked)
		action->setChecked(command->isChecked());
}

QAction* ui::Menus::actionFor(const editor::Command& command) {
	const auto existing = this->actions_.find(command.id);
	if (existing != this->actions_.end())
		return existing->second;

	QAction* action = new QAction(QString::fromStdString(command.text), this->host_);
	action->setCheckable(static_cast<bool>(command.isChecked));
	action->setIconVisibleInMenu(false);
	action->setShortcutContext(Qt::WindowShortcut);

	this->applyShortcuts(command.id, action);

	action->setAutoRepeat(command.id == "edit.undo" || command.id == "edit.redo");

	// Looked up by id: the registry's storage moves when commands are added.
	QObject::connect(action, &QAction::triggered, action, [this, id = command.id]() -> void {
		const editor::Command* current = this->registry_.find(id);
		if (current && current->execute)
			current->execute();

		this->refresh();
	});

	// Hosted so the shortcut works even when no menu shows the action.
	this->host_->addAction(action);

	this->actions_.emplace(command.id, action);
	this->refreshAction(command.id, action);
	return action;
}

QAction* ui::Menus::actionFor(std::string_view id) {
	const editor::Command* command = this->registry_.find(id);
	return command ? this->actionFor(*command) : nullptr;
}

void ui::Menus::refresh() {
	for (const auto& [id, action] : this->actions_)
		this->refreshAction(id, action);
}
