#pragma once

namespace editor {
	class CommandRegistry;
	class Document;

	// Undo, redo, cut, copy, paste and delete on the document's selection.
	// Keeps the registry's state signal in step with the document.
	void registerEditCommands(CommandRegistry& registry, Document& document);
}
