#pragma once
#include "JSONFwd.hpp"
#include "JSONParserResult.hpp"

#include <charconv>
#include <cstdint>
#include <format>
#include <istream>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace base {
	struct JSONParserContext {
	private:
		[[nodiscard]] static std::optional<uint8_t> fromHexCharacter(const char character);
		static void appendCodepoint(std::string& str, const uint32_t codepoint);
		[[nodiscard]] static bool isWhitespaceCharacter(const char character);
		[[nodiscard]] static bool isNumberCharacter(const char character);
		[[nodiscard]] static std::string describeCharacter(const char character);

		template<typename T>
		[[nodiscard]] static bool parseNumberText(const std::string& text, T& output) {
			const char* end = text.data() + text.size();
			const auto [pointer, error] = std::from_chars(text.data(), end, output);

			return error == std::errc() && pointer == end;
		}

		template<typename... Args>
		void setErrorMessage(std::format_string<Args...> format, Args&&... args) {
			if (this->parseResult.isError())
				return;

			this->parseResult = JSONParserResult::error(this->line, this->column, this->position, std::format(format, std::forward<Args>(args)...));
		}

		char peekCharacter();
		char consumeCharacter();

		bool expectCharacter(char expectedCharacter);
		bool expectString(const std::string& expectedString);

		bool skipComment();
		bool skipWhitespace();

		bool parseNull(JSONValue& output);
		bool parseBoolean(JSONValue& output);
		bool parseUnicodeEscape(std::string& result);
		bool parseEscapeSequence(std::string& result);
		bool parseStringInto(std::string& result);
		bool parseString(JSONValue& output);
		bool parseNumber(JSONValue& output);
		bool parseArray(JSONValue& output);
		bool parseObject(JSONValue& output);
	public:
		std::istream& stream;

		int line = 1;
		int column = 1;
		int position = 0;

		JSONParserResult parseResult = JSONParserResult::success();

		explicit JSONParserContext(std::istream& stream) noexcept : stream(stream) {}

		bool parse(JSONValue& output);
	};
}
