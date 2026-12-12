#include "JSONParserContext.hpp"

#include "JSONFwd.hpp"
#include "JSONObject.hpp"
#include "JSONValue.hpp"

#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>
#include <utility>

std::optional<uint8_t> base::JSONParserContext::fromHexCharacter(const char character) {
	if (character >= '0' && character <= '9') return static_cast<uint8_t>(character - '0');
	if (character >= 'a' && character <= 'f') return static_cast<uint8_t>(character - 'a' + 10);
	if (character >= 'A' && character <= 'F') return static_cast<uint8_t>(character - 'A' + 10);

	return std::nullopt;
}

void base::JSONParserContext::appendCodepoint(std::string& str, const uint32_t codepoint) {
	if (codepoint <= 0x7F) {
		str += static_cast<char>(codepoint);
	} else if (codepoint <= 0x7FF) {
		str += static_cast<char>(0xC0 | ((codepoint >> 6) & 0x1F));
		str += static_cast<char>(0x80 | (codepoint & 0x3F));
	} else if (codepoint <= 0xFFFF) {
		str += static_cast<char>(0xE0 | ((codepoint >> 12) & 0x0F));
		str += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
		str += static_cast<char>(0x80 | (codepoint & 0x3F));
	} else if (codepoint <= 0x10FFFF) {
		str += static_cast<char>(0xF0 | ((codepoint >> 18) & 0x07));
		str += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
		str += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
		str += static_cast<char>(0x80 | (codepoint & 0x3F));
	}
}

bool base::JSONParserContext::isWhitespaceCharacter(const char character) {
	return character == ' ' || character == '\t' || character == '\n' || character == '\r';
}

bool base::JSONParserContext::isNumberCharacter(const char character) {
	return (character >= '0' && character <= '9') || character == '-' || character == '+' || character == '.' || character == 'e' || character == 'E';
}

std::string base::JSONParserContext::describeCharacter(const char character) {
	return character == '\0' ? "EOF" : std::string(1, character);
}

char base::JSONParserContext::peekCharacter() {
	int character = this->stream.peek();
	if (character == EOF)
		return '\0';

	return static_cast<char>(character);
}

char base::JSONParserContext::consumeCharacter() {
	int character = this->stream.get();
	if (character == EOF)
		return '\0';

	char charValue = static_cast<char>(character);
	if (charValue == '\n') {
		++this->line;
		this->column = 1;
	} else {
		++this->column;
	}

	++this->position;
	return charValue;
}

bool base::JSONParserContext::expectCharacter(char expectedCharacter) {
	char character = this->consumeCharacter();
	if (character != expectedCharacter) {
		this->setErrorMessage("Expected character '{}', but got '{}'", expectedCharacter, describeCharacter(character));
		return false;
	}

	return true;
}

bool base::JSONParserContext::expectString(const std::string& expectedString) {
	for (const char expectedCharacter : expectedString) {
		if (this->consumeCharacter() != expectedCharacter) {
			this->setErrorMessage("Expected string '{}'", expectedString);
			return false;
		}
	}

	return true;
}

bool base::JSONParserContext::skipComment() {
	const char kind = this->consumeCharacter();
	if (kind == '/') {
		while (this->peekCharacter() != '\0' && this->peekCharacter() != '\n')
			this->consumeCharacter();

		return true;
	}

	if (kind == '*') {
		while (this->peekCharacter() != '\0') {
			if (this->consumeCharacter() == '*' && this->peekCharacter() == '/') {
				this->consumeCharacter();
				return true;
			}
		}

		this->setErrorMessage("Unterminated multi-line comment");
		return false;
	}

	this->setErrorMessage("Unexpected character '/' while parsing JSON");
	return false;
}

bool base::JSONParserContext::skipWhitespace() {
	while (true) {
		const char character = this->peekCharacter();
		if (isWhitespaceCharacter(character)) {
			this->consumeCharacter();
			continue;
		}

		if (character != '/')
			return this->parseResult.isSuccess();

		this->consumeCharacter();
		if (!this->skipComment())
			return false;
	}
}

bool base::JSONParserContext::parseNull(JSONValue& output) {
	if (!this->expectString("null"))
		return false;

	output = nullptr;
	return true;
}

bool base::JSONParserContext::parseBoolean(JSONValue& output) {
	const bool value = this->peekCharacter() == 't';
	if (!this->expectString(value ? "true" : "false"))
		return false;

	output = value;
	return true;
}

bool base::JSONParserContext::parseUnicodeEscape(std::string& result) {
	uint32_t codepoint = 0;
	for (int index = 0; index < 4; ++index) {
		const std::optional<uint8_t> digit = fromHexCharacter(this->consumeCharacter());
		if (!digit) {
			this->setErrorMessage("Invalid Unicode escape sequence");
			return false;
		}

		codepoint = (codepoint << 4) | *digit;
	}

	appendCodepoint(result, codepoint);
	return true;
}

bool base::JSONParserContext::parseEscapeSequence(std::string& result) {
	const char escapeCharacter = this->consumeCharacter();
	switch (escapeCharacter) {
	case '\0':
		this->setErrorMessage("Unterminated escape sequence in string");
		return false;
	case '"':  result += '"';  return true;
	case '\\': result += '\\'; return true;
	case '/':  result += '/';  return true;
	case 'b':  result += '\b'; return true;
	case 'f':  result += '\f'; return true;
	case 'n':  result += '\n'; return true;
	case 'r':  result += '\r'; return true;
	case 't':  result += '\t'; return true;
	case 'u':  return this->parseUnicodeEscape(result);
	default:
		this->setErrorMessage("Invalid escape character '{}'", escapeCharacter);
		return false;
	}
}

bool base::JSONParserContext::parseStringInto(std::string& result) {
	if (!this->expectCharacter('"'))
		return false;

	result.clear();
	while (true) {
		const char character = this->consumeCharacter();
		if (character == '\0') {
			this->setErrorMessage("Unterminated string");
			return false;
		}

		if (character == '"')
			return true;

		if (character == '\\') {
			if (!this->parseEscapeSequence(result))
				return false;
		} else if (static_cast<unsigned char>(character) < 0x20) {
			this->setErrorMessage("Invalid control character in string");
			return false;
		} else {
			result += character;
		}
	}
}

bool base::JSONParserContext::parseString(JSONValue& output) {
	std::string result;
	if (!this->parseStringInto(result))
		return false;

	output = std::move(result);
	return true;
}

bool base::JSONParserContext::parseNumber(JSONValue& output) {
	std::string numberText;
	bool isFloating = false;

	while (isNumberCharacter(this->peekCharacter())) {
		const char character = this->consumeCharacter();
		if (character == '.' || character == 'e' || character == 'E')
			isFloating = true;

		numberText += character;
	}

	if (isFloating) {
		double value = 0;
		if (parseNumberText(numberText, value)) {
			output = value;
			return true;
		}
	} else {
		long long value = 0;
		if (parseNumberText(numberText, value)) {
			if (value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max())
				output = static_cast<int>(value);
			else
				output = static_cast<double>(value);

			return true;
		}
	}

	this->setErrorMessage("Invalid number format '{}'", numberText);
	return false;
}

bool base::JSONParserContext::parseArray(JSONValue& output) {
	if (!this->expectCharacter('[')) return false;
	if (!this->skipWhitespace()) return false;

	JSONArray array;
	if (this->peekCharacter() == ']') {
		this->consumeCharacter();

		output = std::move(array);
		return true;
	}

	while (true) {
		JSONValue element;
		if (!this->parse(element))
			return false;

		array.push_back(std::move(element));
		if (!this->skipWhitespace())
			return false;

		const char character = this->consumeCharacter();
		if (character == ']')
			break;

		if (character != ',') {
			this->setErrorMessage("Expected ',' or ']' in array, got '{}'", describeCharacter(character));
			return false;
		}
	}

	output = std::move(array);
	return true;
}

bool base::JSONParserContext::parseObject(JSONValue& output) {
	if (!this->expectCharacter('{')) return false;
	if (!this->skipWhitespace()) return false;

	JSONObject object;
	if (this->peekCharacter() == '}') {
		this->consumeCharacter();

		output = std::move(object);
		return true;
	}

	while (true) {
		if (!this->skipWhitespace())
			return false;

		if (this->peekCharacter() != '"') {
			this->setErrorMessage("Expected string key in object, got '{}'", describeCharacter(this->peekCharacter()));
			return false;
		}

		std::string key;
		if (!this->parseStringInto(key))
			return false;

		if (!this->skipWhitespace()) return false;
		if (!this->expectCharacter(':')) return false;

		JSONValue value;
		if (!this->parse(value))
			return false;

		object.insert(key, std::move(value));
		if (!this->skipWhitespace())
			return false;

		const char character = this->consumeCharacter();
		if (character == '}')
			break;

		if (character != ',') {
			this->setErrorMessage("Expected ',' or '}}' in object, got '{}'", describeCharacter(character));
			return false;
		}
	}

	output = std::move(object);
	return true;
}

bool base::JSONParserContext::parse(JSONValue& output) {
	if (!this->skipWhitespace())
		return false;

	const char character = this->peekCharacter();
	if (character == 'n') return this->parseNull(output);
	if (character == 't' || character == 'f') return this->parseBoolean(output);
	if (character == '"') return this->parseString(output);
	if (character == '[') return this->parseArray(output);
	if (character == '{') return this->parseObject(output);
	if ((character >= '0' && character <= '9') || character == '-') return this->parseNumber(output);

	this->setErrorMessage("Unexpected character '{}' while parsing JSON", describeCharacter(character));
	return false;
}
