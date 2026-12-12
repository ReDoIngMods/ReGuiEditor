#include "JSONDumper.hpp"

#include "JSONObject.hpp"
#include "JSONValue.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

void base::JSONDumper::writeIndent() {
	if (!this->prettyPrint)
		return;

	for (int index = 0; index < this->indentLevel; ++index)
		this->stream << this->indentCharacter;
}

void base::JSONDumper::writeNewLine() {
	if (this->prettyPrint)
		this->stream << '\n';
}

void base::JSONDumper::beginContainer(const char openCharacter) {
	this->stream << openCharacter;
	++this->indentLevel;
}

void base::JSONDumper::beginItem(bool& isFirstItem) {
	if (!isFirstItem)
		this->stream << ',';

	isFirstItem = false;
	this->writeNewLine();
	this->writeIndent();
}

void base::JSONDumper::endContainer(const char closeCharacter, const bool hasItems) {
	--this->indentLevel;
	if (hasItems) {
		this->writeNewLine();
		this->writeIndent();
	}

	this->stream << closeCharacter;
}

void base::JSONDumper::dumpString(const std::string& value) {
	this->stream << '"';

	for (const char character : value) {
		switch (character) {
		case '"':  this->stream << "\\\""; break;
		case '\\': this->stream << "\\\\"; break;
		case '\b': this->stream << "\\b"; break;
		case '\f': this->stream << "\\f"; break;
		case '\n': this->stream << "\\n"; break;
		case '\r': this->stream << "\\r"; break;
		case '\t': this->stream << "\\t"; break;
		default:
			if (static_cast<unsigned char>(character) < 0x20)
				this->stream << std::format("\\u{:04X}", static_cast<unsigned>(static_cast<unsigned char>(character)));
			else
				this->stream << character;

			break;
		}
	}

	this->stream << '"';
}

void base::JSONDumper::dumpDouble(const double value) {
	if (!std::isfinite(value)) {
		this->stream << "null";
		return;
	}

	const std::string text = std::format("{}", value);
	this->stream << text;
	if (text.find_first_of(".e") == std::string::npos)
		this->stream << ".0";
}

void base::JSONDumper::dumpObject(const JSONObject& object) {
	this->beginContainer('{');

	// The object's own order is arbitrary; sorted keys keep a file stable between dumps.
	std::vector<const std::pair<const std::string, JSONValue>*> entries;
	for (const auto& entry : object.getValues())
		entries.push_back(&entry);

	std::sort(entries.begin(), entries.end(), [](const auto* left, const auto* right) -> bool { return left->first < right->first; });

	bool isFirstItem = true;
	for (const auto* entry : entries) {
		if (entry->second.isType(JSONType::Null) || entry->second.isType(JSONType::None))
			continue;

		this->beginItem(isFirstItem);
		this->dumpString(entry->first);
		this->stream << (this->prettyPrint ? " : " : ":");
		this->dumpValue(entry->second);
	}

	this->endContainer('}', !isFirstItem);
}

void base::JSONDumper::dumpArray(const JSONArray& array) {
	this->beginContainer('[');

	bool isFirstItem = true;
	for (const JSONValue& item : array) {
		this->beginItem(isFirstItem);
		this->dumpValue(item);
	}

	this->endContainer(']', !isFirstItem);
}

void base::JSONDumper::dumpValue(const JSONValue& value) {
	switch (value.getType()) {
	case JSONType::Null: this->stream << "null"; return;
	case JSONType::Boolean: this->stream << (value.as<bool>() ? "true" : "false"); return;
	case JSONType::Integer: this->stream << value.as<int>(); return;
	case JSONType::FloatingPoint: this->dumpDouble(value.as<double>()); return;
	case JSONType::String: this->dumpString(value.as<std::string>()); return;
	case JSONType::Object: this->dumpObject(value.as<JSONObject>()); return;
	case JSONType::Array: this->dumpArray(value.as<JSONArray>()); return;
	default:
		throw std::runtime_error("Invalid JSON type");
	}
}

void base::JSONValue::dump(std::string& str, bool prettyPrint, const char indentCharacter) const {
	str = this->dump(prettyPrint, indentCharacter);
}

void base::JSONValue::dump(std::ostream& stream, bool prettyPrint, const char indentCharacter) const {
	JSONDumper dumper(stream, prettyPrint, indentCharacter);
	dumper.dumpValue(*this);
}

std::string base::JSONValue::dump(bool prettyPrint, const char indentCharacter) const {
	std::ostringstream stream;
	this->dump(stream, prettyPrint, indentCharacter);

	return stream.str();
}
