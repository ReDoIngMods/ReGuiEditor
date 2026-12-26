#pragma once

class QWidget;

namespace scripting {
	class ApiRegistry;
}

namespace ui {
	// The operations that work the editor's own windows (menus, dialogs, panels) the way a user would, with events sent inside the program: the real
	// mouse and keyboard are not touched. `ui.windows` and `ui.widgets` show what there is, `ui.click`, `ui.drag`, `ui.key` and `ui.type` act on it. The game GUI
	// on the canvas has its own `input.*` operations.
	void registerUiApi(scripting::ApiRegistry& api, QWidget& mainWindow);
}
