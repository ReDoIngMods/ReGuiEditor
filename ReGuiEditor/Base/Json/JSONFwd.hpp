#pragma once
#include <concepts>
#include <cstdint>
#include <type_traits>
#include <variant>
#include <vector>

namespace base {

enum class JSONType : uint8_t {
	None,
	Null,
	Boolean,
	FloatingPoint,
	Integer,
	String,
	Object,
	Array
};

template<typename T, typename Variant>
struct is_variant_member;

template<typename T, typename... Ts>
struct is_variant_member<T, std::variant<Ts...>> : std::bool_constant<(std::same_as<T, Ts> || ...)> {};

template<typename T, typename Variant>
concept is_variant_member_concept = is_variant_member<T, Variant>::value;

class JSONValue;
class JSONObject;
using JSONArray = std::vector<JSONValue>;

template<typename T>
struct JSONConverter;
}
