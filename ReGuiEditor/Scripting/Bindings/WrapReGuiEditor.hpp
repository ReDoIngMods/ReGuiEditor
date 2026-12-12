#pragma once

#include <LuaJIT/lua.h>

namespace MyGUI::xml {
	class Element;
}

namespace scripting {
	// Adds what the editor offers to scripts to the `reguieditor` table: `xml` and `fs`.
	class WrapReGuiEditor final {
		static void pushElement(lua_State* L, MyGUI::xml::Element* element);

		static int xml_parse(lua_State* L);

		static int fs_exists(lua_State* L);
		static int fs_readText(lua_State* L);
		static int fs_writeText(lua_State* L);
	public:
		static void wrap(lua_State* L);
	};
}
