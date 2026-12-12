#pragma once
#include "JSONArchive.hpp"
#include "JSONValue.hpp"

#include <string>
#include <type_traits>

namespace base {

struct JSONSerializable {
	virtual ~JSONSerializable() = default;

	[[nodiscard]] virtual JSONValue serialize() const = 0;
	[[nodiscard]] virtual bool deserialize(const JSONValue& value) = 0;
};

template<typename T> requires std::is_base_of_v<JSONSerializable, T>
struct JSONConverter<T> {
	[[nodiscard]] static JSONValue toJSON(const T& value) { return value.serialize(); }
	[[nodiscard]] static bool fromJSON(const JSONValue& value, T& output) { return output.deserialize(value); }
};

class JSONFieldSerializable : public JSONSerializable {
	std::string failedKey_;
protected:
	virtual void bind(JSONArchive& archive) = 0;
public:
	[[nodiscard]] JSONValue serialize() const final {
		JSONArchive archive = JSONArchive::writer();
		const_cast<JSONFieldSerializable*>(this)->bind(archive);

		return archive.finish();
	}

	[[nodiscard]] bool deserialize(const JSONValue& value) final {
		JSONArchive archive = JSONArchive::reader(value);
		this->bind(archive);

		this->failedKey_ = archive.getFailedKey();
		return archive.isValid();
	}

	[[nodiscard]] const std::string& getFailedKey() const { return this->failedKey_; }
};
}
