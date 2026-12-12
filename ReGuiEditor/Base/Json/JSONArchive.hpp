#pragma once
#include "JSONFwd.hpp"
#include "JSONObject.hpp"
#include "JSONValue.hpp"

#include <string>
#include <utility>

namespace base {

class JSONArchive {
	const JSONValue* source_ = nullptr;
	JSONObject sink_;
	std::string failedKey_;
	bool failed_ = false;

	explicit JSONArchive(const JSONValue* source) : source_(source), failed_(source && !source->isType(JSONType::Object)) {}
public:
	[[nodiscard]] static JSONArchive reader(const JSONValue& value) { return JSONArchive(&value); }
	[[nodiscard]] static JSONArchive writer() { return JSONArchive(nullptr); }

	[[nodiscard]] bool isReading() const { return this->source_ != nullptr; }
	[[nodiscard]] bool isValid() const { return !this->failed_; }
	[[nodiscard]] explicit operator bool() const { return !this->failed_; }

	[[nodiscard]] const std::string& getFailedKey() const { return this->failedKey_; }

	template<typename T>
	void field(const std::string& key, T& member) {
		if (this->failed_)
			return;

		if (!this->source_)
			this->sink_.insert(key, JSONValue::from(member));
		else if (!(*this->source_)[key].get(member))
			this->fail(key);
	}

	template<typename T>
	void optional(const std::string& key, T& member) {
		if (this->source_ && (*this->source_)[key].isType(JSONType::None))
			return;

		this->field(key, member);
	}

	[[nodiscard]] JSONValue finish() { return std::move(this->sink_); }
private:
	void fail(const std::string& key) {
		this->failed_ = true;
		this->failedKey_ = key;
	}
};
}
