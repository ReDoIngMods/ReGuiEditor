#pragma once
#include <memory>
#include <string>
#include <unordered_map>

namespace base {

class JSONValue;

class JSONObject {
	struct Impl;
	std::unique_ptr<Impl> impl_;
public:
	template<bool IsConst>
	class basic_iterator;

	using iterator = basic_iterator<false>;
	using const_iterator = basic_iterator<true>;

	JSONObject();
	~JSONObject();

	JSONObject(const JSONObject& other);
	JSONObject(JSONObject&& other) noexcept;

	JSONObject& operator=(const JSONObject& other);
	JSONObject& operator=(JSONObject&& other) noexcept;

	[[nodiscard]] iterator begin();
	[[nodiscard]] iterator end();

	[[nodiscard]] const_iterator begin() const;
	[[nodiscard]] const_iterator end() const;

	[[nodiscard]] const_iterator cbegin() const;
	[[nodiscard]] const_iterator cend() const;

	[[nodiscard]] const_iterator find(const std::string& key) const;
	[[nodiscard]] iterator find(const std::string& key);

	[[nodiscard]] const JSONValue& operator[](const std::string& key) const;
	[[nodiscard]] JSONValue& operator[](const std::string& key);

	[[nodiscard]] const JSONValue& at(const std::string& key) const;
	[[nodiscard]] JSONValue& at(const std::string& key);

	[[nodiscard]] bool contains(const std::string& key) const;

	void insert(const std::string& key, JSONValue value);

	void erase(const std::string& key);

	[[nodiscard]] std::size_t size() const;
	[[nodiscard]] bool empty() const;

	[[nodiscard]] const std::unordered_map<std::string, JSONValue>& getValues() const;

	[[nodiscard]] bool operator==(const JSONObject& other) const;
};
}
