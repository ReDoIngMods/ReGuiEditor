#pragma once
#include <string>

namespace base {

class JSONParserResult {
	int line_ = 0;
	int column_ = 0;
	int position_ = 0;
	std::string message_ = "No error";
	bool success_ = true;

	JSONParserResult(int line, int column, int position, const std::string& message) : line_(line), column_(column), position_(position), message_(message), success_(false) {}
public:
	JSONParserResult() = default;

	static JSONParserResult success() { return JSONParserResult(); }
	static JSONParserResult error(int line, int column, int position, const std::string& message) { return JSONParserResult(line, column, position, message); }

	explicit operator bool() const { return this->success_; }

	[[nodiscard]] bool isSuccess() const { return this->success_; }
	[[nodiscard]] bool isError() const { return !this->success_; }

	[[nodiscard]] int getLine() const { return this->line_; }
	[[nodiscard]] int getColumn() const { return this->column_; }
	[[nodiscard]] int getPosition() const { return this->position_; }

	[[nodiscard]] const std::string& getMessage() const { return this->message_; }

	[[nodiscard]] std::string createErrorMessage() const {
		return "error at line " + std::to_string(this->line_) + ", column " + std::to_string(this->column_) + ": " + this->message_;
	}
};
}
