#include "JSONObject.hpp"
#include "JSONValue.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

struct base::JSONObject::Impl {
	std::unordered_map<std::string, JSONValue> values_;
};

base::JSONObject::JSONObject() : impl_(std::make_unique<Impl>()) {}
base::JSONObject::~JSONObject() = default;

base::JSONObject::JSONObject(const base::JSONObject& other) : impl_(std::make_unique<Impl>(*other.impl_)) {}
base::JSONObject::JSONObject(base::JSONObject&& other) noexcept = default;

base::JSONObject& base::JSONObject::operator=(const base::JSONObject& other) {
	if (this != &other) this->impl_ = std::make_unique<Impl>(*other.impl_);
	return *this;
}
base::JSONObject& base::JSONObject::operator=(base::JSONObject&& other) noexcept = default;

base::JSONObject::iterator base::JSONObject::begin() { return iterator(this->impl_->values_.begin()); }
base::JSONObject::iterator base::JSONObject::end() { return iterator(this->impl_->values_.end()); }

base::JSONObject::const_iterator base::JSONObject::begin() const { return const_iterator(this->impl_->values_.begin()); }
base::JSONObject::const_iterator base::JSONObject::end() const { return const_iterator(this->impl_->values_.end()); }

base::JSONObject::const_iterator base::JSONObject::cbegin() const { return this->begin(); }
base::JSONObject::const_iterator base::JSONObject::cend() const { return this->end(); }

base::JSONObject::const_iterator base::JSONObject::find(const std::string& key) const { return const_iterator(this->impl_->values_.find(key)); }
base::JSONObject::iterator base::JSONObject::find(const std::string& key) { return iterator(this->impl_->values_.find(key)); }

const base::JSONValue& base::JSONObject::operator[](const std::string& key) const { return this->impl_->values_.at(key); }
base::JSONValue& base::JSONObject::operator[](const std::string& key) { return this->impl_->values_[key]; }

const base::JSONValue& base::JSONObject::at(const std::string& key) const { return this->impl_->values_.at(key); }
base::JSONValue& base::JSONObject::at(const std::string& key) { return this->impl_->values_.at(key); }

bool base::JSONObject::contains(const std::string& key) const { return this->impl_->values_.contains(key); }

void base::JSONObject::insert(const std::string& key, base::JSONValue value) { this->impl_->values_.insert({ key, std::move(value) }); }

void base::JSONObject::erase(const std::string& key) { this->impl_->values_.erase(key); }
std::size_t base::JSONObject::size() const { return this->impl_->values_.size(); }
bool base::JSONObject::empty() const { return this->impl_->values_.empty(); }

const std::unordered_map<std::string, base::JSONValue>& base::JSONObject::getValues() const { return this->impl_->values_; }

bool base::JSONObject::operator==(const base::JSONObject& other) const { return this->impl_->values_ == other.impl_->values_; }
