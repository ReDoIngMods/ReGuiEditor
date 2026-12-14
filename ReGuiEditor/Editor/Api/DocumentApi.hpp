#pragma once

namespace platform {
	class FileSystem;
}

namespace scripting {
	class ApiRegistry;
	class LuaRuntime;
}

namespace editor {
	class CommandRegistry;
	class ContentBrowser;
	class Document;

	struct DocumentApiDeps {
		Document& document;
		CommandRegistry& commands;
		ContentBrowser& browser;
		platform::FileSystem& fileSystem;
	};

	// The operations on the layout: `document`, `widget`, `selection`, `commands` and `content`.
	void registerDocumentApi(scripting::ApiRegistry& api, const DocumentApiDeps& deps);
}
