#pragma once
#include "JSONFwd.hpp"
#include "JSONObject.hpp"
#include "JSONValue.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace base {

template<typename T>
struct JSONEnumNames;

template<typename T> requires (std::is_enum_v<T> && requires { JSONEnumNames<T>::values; })
struct JSONConverter<T> {
	[[nodiscard]] static JSONValue toJSON(const T& value) {
		for (const auto& [enumerator, name] : JSONEnumNames<T>::values) {
			if (enumerator == value)
				return JSONValue(std::string(name));
		}

		return JSONValue::fromNull();
	}

	[[nodiscard]] static bool fromJSON(const JSONValue& value, T& output) {
		const std::string* text = value.get<std::string>();
		if (!text)
			return false;

		for (const auto& [enumerator, name] : JSONEnumNames<T>::values) {
			if (name == *text) {
				output = enumerator;
				return true;
			}
		}

		return false;
	}
};

template<>
struct JSONConverter<JSONValue> {
	[[nodiscard]] static JSONValue toJSON(const JSONValue& value) { return value; }

	[[nodiscard]] static bool fromJSON(const JSONValue& value, JSONValue& output) {
		output = value;
		return true;
	}
};

template<typename T>
struct JSONConverter<std::vector<T>> {
	[[nodiscard]] static JSONValue toJSON(const std::vector<T>& values) {
		JSONArray array;
		array.reserve(values.size());
		for (const T& element : values)
			array.push_back(JSONValue::from(element));

		return array;
	}

	[[nodiscard]] static bool fromJSON(const JSONValue& value, std::vector<T>& output) {
		const JSONArray* array = value.get<JSONArray>();
		if (!array)
			return false;

		std::vector<T> result;
		result.reserve(array->size());
		for (const JSONValue& item : *array) {
			T element{};
			if (!item.get(element))
				return false;

			result.push_back(std::move(element));
		}

		output = std::move(result);
		return true;
	}
};

template<typename T>
struct JSONConverter<std::unordered_map<std::string, T>> {
	[[nodiscard]] static JSONValue toJSON(const std::unordered_map<std::string, T>& values) {
		JSONObject object;
		for (const auto& [key, element] : values)
			object.insert(key, JSONValue::from(element));

		return object;
	}

	[[nodiscard]] static bool fromJSON(const JSONValue& value, std::unordered_map<std::string, T>& output) {
		const JSONObject* object = value.get<JSONObject>();
		if (!object)
			return false;

		std::unordered_map<std::string, T> result;
		for (const auto& [key, item] : *object) {
			T element{};
			if (!item.get(element))
				return false;

			result.emplace(key, std::move(element));
		}

		output = std::move(result);
		return true;
	}
};

template<typename T>
struct JSONConverter<std::optional<T>> {
	[[nodiscard]] static JSONValue toJSON(const std::optional<T>& value) {
		return value ? JSONValue::from(*value) : JSONValue::fromNull();
	}

	[[nodiscard]] static bool fromJSON(const JSONValue& value, std::optional<T>& output) {
		if (value.isType(JSONType::None) || value.isType(JSONType::Null)) {
			output.reset();
			return true;
		}

		T element{};
		if (!value.get(element))
			return false;

		output = std::move(element);
		return true;
	}
};
}
