#include "EditCommands.hpp"

#include "CommandRegistry.hpp"

#include <Editor/Document/Document.hpp>

void editor::registerEditCommands(editor::CommandRegistry& registry, editor::Document& document) {
	const auto hasSelection = [&document]() -> bool {
		return document.getSelection().getNode() != nullptr;
	};

	registry.add({ "edit.undo", "Undo", { "Ctrl+Z" }, [&document]() -> bool { return document.canUndo(); }, {}, [&document]() -> void { (void)document.undo(); } });
	registry.add({ "edit.redo", "Redo", { "Ctrl+Y", "Ctrl+Shift+Z" }, [&document]() -> bool { return document.canRedo(); }, {}, [&document]() -> void { (void)document.redo(); } });

	registry.add({ "edit.cut", "Cut", { "Ctrl+X" }, hasSelection, {}, [&document]() -> void {
		if (document.getSelection().getId())
			(void)document.cut(*document.getSelection().getId());
	} });

	registry.add({ "edit.copy", "Copy", { "Ctrl+C" }, hasSelection, {}, [&document]() -> void {
		if (document.getSelection().getId())
			(void)document.copy(*document.getSelection().getId());
	} });

	registry.add({ "edit.paste", "Paste", { "Ctrl+V" }, [&document]() -> bool { return document.canPaste(); }, {}, [&document]() -> void {
		if (!document.getLayoutTree())
			return;

		const base::Uuid parentId = document.getSelection().getId() ? *document.getSelection().getId() : document.getLayoutTree()->uniqueId;
		(void)document.paste(parentId);
	} });

	registry.add({ "edit.delete", "Delete", { "Del" }, hasSelection, {}, [&document]() -> void {
		if (document.getSelection().getId())
			(void)document.deleteWidget(*document.getSelection().getId());
	} });

	document.onHistoryChanged.connect([&registry]() -> void { registry.onStateChanged.emit(); });
	document.getSelection().onChanged.connect([&registry]() -> void { registry.onStateChanged.emit(); });
}
