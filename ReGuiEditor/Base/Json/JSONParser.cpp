#include "JSONParserContext.hpp"

#include "JSONParserResult.hpp"
#include "JSONValue.hpp"

#include <istream>
#include <sstream>
#include <string>

base::JSONParserResult base::JSONValue::parse(std::istream& stream, JSONValue& output) {
	base::JSONParserContext parser(stream);
	if (!parser.parse(output))
		return parser.parseResult;

	return JSONParserResult::success();
}

base::JSONParserResult base::JSONValue::parse(const std::string& jsonStr, JSONValue& output) {
	std::istringstream stream(jsonStr);
	return JSONValue::parse(stream, output);
}
