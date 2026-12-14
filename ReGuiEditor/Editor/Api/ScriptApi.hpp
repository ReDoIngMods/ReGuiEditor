#pragma once

namespace platform {
	class FileSystem;
}

namespace scripting {
	class ApiRegistry;
	class LuaRuntime;
}

namespace editor {
	struct ScriptApiDeps {
		scripting::LuaRuntime& lua;
		platform::FileSystem& fileSystem;
	};

	// The operations on scripting and diagnostics: `lua`, `log` and `meta`.
	void registerScriptApi(scripting::ApiRegistry& api, const ScriptApiDeps& deps);
}
