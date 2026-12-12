#pragma once
#include "JSONFwd.hpp"

#include <ostream>
#include <string>

namespace base {
	struct JSONDumper {
		std::ostream& stream;
		bool prettyPrint;
		const char indentCharacter;
		int indentLevel;

		JSONDumper(std::ostream& stream, bool prettyPrint, const char indentCharacter) : stream(stream), prettyPrint(prettyPrint), indentCharacter(indentCharacter), indentLevel(0) {}

		void writeIndent();
		void writeNewLine();
		void beginContainer(const char openCharacter);
		void beginItem(bool& isFirstItem);
		void endContainer(const char closeCharacter, const bool hasItems);
		void dumpString(const std::string& value);
		void dumpDouble(const double value);
		void dumpObject(const JSONObject& object);
		void dumpArray(const JSONArray& array);
		void dumpValue(const JSONValue& value);
	};
}
