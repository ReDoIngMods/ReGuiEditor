#include "EditCommands.hpp"

#include "CommandRegistry.hpp"

#include <Editor/Document/Document.hpp>

void editor::registerEditCommands(editor::CommandRegistry& registry, editor::Document& document) {
	const auto hasSelection = [&document]() -> bool {
		return document.getSelection().getNode() != nullptr;
	};

	// The root of the layout is always there: it cannot be cut or deleted.
	const auto canRemove = [&document]() -> bool {
		const std::optional<editor::LayoutTreeNode>& tree = document.getLayoutTree();
		const std::optional<base::Uuid>& selected = document.getSelection().getId();
		return document.getSelection().getNode() != nullptr && tree && selected && *selected != tree->uniqueId;
	};

	registry.add({ "edit.undo", "Undo", { "Ctrl+Z" }, [&document]() -> bool { return document.canUndo(); }, {}, [&document]() -> void { (void)document.undo(); } });
	registry.add({ "edit.redo", "Redo", { "Ctrl+Y", "Ctrl+Shift+Z" }, [&document]() -> bool { return document.canRedo(); }, {}, [&document]() -> void { (void)document.redo(); } });

	registry.add({ "edit.cut", "Cut", { "Ctrl+X" }, canRemove, {}, [&document]() -> void {
		(void)document.cut(document.getSelection().getTopLevelIds());
	} });

	registry.add({ "edit.copy", "Copy", { "Ctrl+C" }, hasSelection, {}, [&document]() -> void {
		(void)document.copy(document.getSelection().getTopLevelIds());
	} });

	registry.add({ "edit.paste", "Paste", { "Ctrl+V" }, [&document]() -> bool { return document.canPaste(); }, {}, [&document]() -> void {
		if (!document.getLayoutTree())
			return;

		if (const std::optional<base::Uuid> parentId = document.getDefaultParentId())
			(void)document.paste(*parentId);
	} });

	registry.add({ "edit.delete", "Delete", { "Del" }, canRemove, {}, [&document]() -> void {
		(void)document.deleteWidgets(document.getSelection().getTopLevelIds());
	} });

	document.onHistoryChanged.connect([&registry]() -> void { registry.onStateChanged.emit(); });
	document.getSelection().onChanged.connect([&registry]() -> void { registry.onStateChanged.emit(); });
}
