#pragma once
#include "JSONFwd.hpp"
#include "JSONObject.hpp"
#include "JSONValue.hpp"

#include <string>
#include <type_traits>

namespace base {
	inline std::size_t combineJSONHash(std::size_t seed, std::size_t valueHash) {
		return seed ^ (valueHash + static_cast<std::size_t>(0x9E3779B97F4A7C15ull) + (seed << 6) + (seed >> 2));
	}
}

namespace std {
	template<> struct hash<base::JSONValue > { [[nodiscard]] std::size_t operator()(const base::JSONValue& value) const; };
	template<> struct hash<base::JSONObject> { [[nodiscard]] std::size_t operator()(const base::JSONObject& object) const; };
	template<> struct hash<base::JSONArray > { [[nodiscard]] std::size_t operator()(const base::JSONArray& array) const; };

	inline std::size_t hash<base::JSONValue>::operator()(const base::JSONValue& value) const {
		std::size_t payloadHash = 0;

		switch (value.getType()) {
		case base::JSONType::None:
		case base::JSONType::Null:
			break;
		case base::JSONType::Boolean:
			payloadHash = std::hash<bool>()(value.as<bool>());
			break;
		case base::JSONType::FloatingPoint:
			payloadHash = std::hash<double>()(value.as<double>());
			break;
		case base::JSONType::Integer:
			payloadHash = std::hash<int>()(value.as<int>());
			break;
		case base::JSONType::String:
			payloadHash = std::hash<std::string>()(value.as<std::string>());
			break;
		case base::JSONType::Object:
			payloadHash = std::hash<base::JSONObject>()(value.as<base::JSONObject>());
			break;
		case base::JSONType::Array:
			payloadHash = std::hash<base::JSONArray>()(value.as<base::JSONArray>());
			break;
		}

		return base::combineJSONHash(static_cast<std::size_t>(value.getType()), payloadHash);
	}

	inline std::size_t hash<base::JSONObject>::operator()(const base::JSONObject& object) const {
		std::size_t hashValue = 0;
		for (const auto& [key, value] : object)
			hashValue ^= base::combineJSONHash(std::hash<std::string>()(key), std::hash<base::JSONValue>()(value));

		return hashValue;
	}

	inline std::size_t hash<base::JSONArray>::operator()(const base::JSONArray& array) const {
		std::size_t hashValue = 0;
		for (const auto& value : array)
			hashValue = base::combineJSONHash(hashValue, std::hash<base::JSONValue>()(value));

		return hashValue;
	}
}
