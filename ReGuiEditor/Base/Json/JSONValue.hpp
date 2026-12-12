#pragma once
#include "JSONFwd.hpp"
#include "JSONObject.hpp"
#include "JSONParserResult.hpp"

#include <array>
#include <istream>
#include <iterator>
#include <limits>
#include <ostream>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>

namespace base {

class JSONValue {
public:
	using variant_type = std::variant<std::nullptr_t, bool, int, double, std::string, JSONObject, JSONArray>;
private:
	JSONType type_;
	variant_type value_;
public:
	JSONValue() : type_(JSONType::None), value_(nullptr) {}
	JSONValue(std::nullptr_t) : type_(JSONType::Null), value_(nullptr) {}
	JSONValue(bool value) : type_(JSONType::Boolean), value_(value) {}
	JSONValue(int value) : type_(JSONType::Integer), value_(value) {}
	JSONValue(double value) : type_(JSONType::FloatingPoint), value_(value) {}
	JSONValue(const char* value) : type_(JSONType::String), value_(std::string(value)) {}
	JSONValue(const std::string& value) : type_(JSONType::String), value_(value) {}
	JSONValue(std::string&& value) : type_(JSONType::String), value_(std::move(value)) {}
	JSONValue(const JSONObject& value) : type_(JSONType::Object), value_(value) {}
	JSONValue(JSONObject&& value) : type_(JSONType::Object), value_(std::move(value)) {}
	JSONValue(const JSONArray& value) : type_(JSONType::Array), value_(value) {}
	JSONValue(JSONArray&& value) : type_(JSONType::Array), value_(std::move(value)) {}

	static JSONValue fromNull() { return JSONValue(nullptr); }
	static JSONValue fromBoolean(bool value) { return JSONValue(value); }
	static JSONValue fromInteger(int value) { return JSONValue(value); }
	static JSONValue fromFloatingPoint(double value) { return JSONValue(value); }
	static JSONValue fromString(const std::string& value) { return JSONValue(value); }
	static JSONValue fromString(std::string&& value) { return JSONValue(std::move(value)); }
	static JSONValue fromObject(const JSONObject& value) { return JSONValue(value); }
	static JSONValue fromObject(JSONObject&& value) { return JSONValue(std::move(value)); }
	static JSONValue fromArray(const JSONArray& value) { return JSONValue(value); }
	static JSONValue fromArray(JSONArray&& value) { return JSONValue(std::move(value)); }

	[[nodiscard]] bool operator==(const JSONValue& other) const = default;

	[[nodiscard]] JSONType getType() const { return this->type_; }
	[[nodiscard]] bool isType(JSONType type) const { return this->type_ == type; }

	template<typename T>
	[[nodiscard]] const T* get() const {
		static_assert(is_variant_member_concept<T, variant_type>, "Type T must be a member of JSONValue::variant_type");
		return std::get_if<T>(&this->value_);
	}

	template<typename T>
	[[nodiscard]] T* get() {
		static_assert(is_variant_member_concept<T, variant_type>, "Type T must be a member of JSONValue::variant_type");
		return std::get_if<T>(&this->value_);
	}

	template<typename T>
	[[nodiscard]] bool get(T& output) const {
		if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) {
			if (const int* integer = this->get<int>()) {
				if constexpr (std::is_integral_v<T>) {
					if (!std::in_range<T>(*integer))
						return false;
				}

				output = static_cast<T>(*integer);
				return true;
			}

			if (const double* number = this->get<double>()) {
				if constexpr (std::is_integral_v<T>) {
					if (!(*number >= static_cast<double>(std::numeric_limits<T>::lowest()) && *number <= static_cast<double>(std::numeric_limits<T>::max()) && *number == std::trunc(*number)))
						return false;
				}

				output = static_cast<T>(*number);
				return true;
			}

			return false;
		} else if constexpr (is_variant_member_concept<T, variant_type>) {
			const T* value = this->get<T>();
			if (!value)
				return false;

			output = *value;
			return true;
		} else {
			return JSONConverter<T>::fromJSON(*this, output);
		}
	}

	template<typename T>
	[[nodiscard]] static JSONValue from(const T& value) {
		if constexpr (std::is_same_v<T, bool>) {
			return JSONValue(value);
		} else if constexpr (std::is_integral_v<T>) {
			return std::in_range<int>(value) ? JSONValue(static_cast<int>(value)) : JSONValue(static_cast<double>(value));
		} else if constexpr (std::is_floating_point_v<T>) {
			return JSONValue(static_cast<double>(value));
		} else if constexpr (std::is_constructible_v<JSONValue, const T&>) {
			return JSONValue(value);
		} else {
			return JSONConverter<T>::toJSON(value);
		}
	}

	template<typename T>
	[[nodiscard]] T getOr(T fallback) const {
		T output{};
		return this->get(output) ? output : fallback;
	}

	[[nodiscard]] std::string getOr(const char* fallback) const { return this->getOr<std::string>(fallback); }

	[[nodiscard]] const JSONValue& operator[](const std::string& key) const;
	[[nodiscard]] const JSONValue& operator[](std::size_t index) const;

	template<typename T>
	[[nodiscard]] const T& as() const {
		static_assert(is_variant_member_concept<T, variant_type>, "Type T must be a member of JSONValue::variant_type");
		if (!std::holds_alternative<T>(this->value_))
			throw std::bad_variant_access();

		return std::get<T>(this->value_);
	}

	template<typename T>
	[[nodiscard]] T& as() {
		static_assert(is_variant_member_concept<T, variant_type>, "Type T must be a member of JSONValue::variant_type");
		if (!std::holds_alternative<T>(this->value_))
			throw std::bad_variant_access();

		return std::get<T>(this->value_);
	}

	void dump(std::string& str, bool prettyPrint = false, const char indentCharacter = ' ') const;
	void dump(std::ostream& stream, bool prettyPrint = false, const char indentCharacter = ' ') const;
	[[nodiscard]] std::string dump(bool prettyPrint = false, const char indentCharacter = ' ') const;

	[[nodiscard]] static JSONParserResult parse(std::istream& stream, JSONValue& output);
	[[nodiscard]] static JSONParserResult parse(const std::string& jsonString, JSONValue& output);
};

template<bool IsConst>
class JSONObject::basic_iterator {
	using underlying_type = std::conditional_t<IsConst, std::unordered_map<std::string, JSONValue>::const_iterator, std::unordered_map<std::string, JSONValue>::iterator>;
public:
	using iterator_category = std::forward_iterator_tag;
	using value_type = std::pair<const std::string, JSONValue>;
	using difference_type = std::ptrdiff_t;
	using pointer = std::conditional_t<IsConst, const value_type*, value_type*>;
	using reference = std::conditional_t<IsConst, const value_type&, value_type&>;
private:
	underlying_type iterator_;
public:
	explicit basic_iterator(underlying_type iterator) : iterator_(iterator) {}

	[[nodiscard]] reference operator*() const { return *this->iterator_; }
	[[nodiscard]] pointer operator->() const { return &(*this->iterator_); }

	[[nodiscard]] bool operator==(const basic_iterator& other) const = default;

	basic_iterator& operator++() { ++this->iterator_; return *this; }
	basic_iterator operator++(int) { basic_iterator previous = *this; ++this->iterator_; return previous; }
};

inline const JSONValue& JSONValue::operator[](const std::string& key) const {
	static const JSONValue none;

	const JSONObject* object = this->get<JSONObject>();
	if (!object)
		return none;

	const auto iterator = object->find(key);
	return iterator == object->end() ? none : iterator->second;
}

inline const JSONValue& JSONValue::operator[](std::size_t index) const {
	static const JSONValue none;

	const JSONArray* array = this->get<JSONArray>();
	return array && index < array->size() ? (*array)[index] : none;
}
}
