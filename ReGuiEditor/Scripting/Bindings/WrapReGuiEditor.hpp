#pragma once

#include <LuaJIT/lua.h>

namespace MyGUI::xml {
	class Element;
}

namespace scripting {
	class ApiRegistry;

	// Adds what the editor offers to scripts to the `reguieditor` table: `xml` and `fs`, and a namespace for every group of operations in the API registry.
	// The registry is read when a script asks for a namespace, so operations that are added after the Lua state opened are there too.
	class WrapReGuiEditor final {
		static void pushElement(lua_State* L, MyGUI::xml::Element* element);

		static int xml_parse(lua_State* L);

		static int fs_exists(lua_State* L);
		static int fs_readText(lua_State* L);
		static int fs_writeText(lua_State* L);

		static void declareNativeOperations(ApiRegistry& api);

		// reguieditor.<namespace>: a table of the registry's operations in that namespace.
		static int reguieditor_index(lua_State* L);
		// Calls the operation named by the upvalue, with a table of named parameters or with the parameters in order. Returns the number of results, or -1 with the error message on the stack.
		static int invokeOperation(lua_State* L);
		static int api_call(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
