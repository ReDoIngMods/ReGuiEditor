#include "PatternMatcher.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <string>

bool gamegui::PatternMatcher::matchWildcard(const std::string& pattern, const std::string& str) {
	size_t patternIndex = 0;
	size_t stringIndex = 0;

	size_t starPatternIndex = std::string::npos;
	size_t starStringIndex = 0;

	while (stringIndex < str.size()) {
		const bool patternMatches = patternIndex < pattern.size() && (pattern[patternIndex] == str[stringIndex] || pattern[patternIndex] == '?');
		if (patternMatches) {
			++patternIndex;
			++stringIndex;
		} else if (patternIndex < pattern.size() && pattern[patternIndex] == '*') {
			starPatternIndex = patternIndex++;
			starStringIndex = stringIndex;
		} else if (starPatternIndex != std::string::npos) {
			patternIndex = starPatternIndex + 1;
			stringIndex = ++starStringIndex;
		} else {
			return false;
		}
	}

	while (patternIndex < pattern.size() && pattern[patternIndex] == '*')
		++patternIndex;

	return patternIndex == pattern.size();
}

gamegui::PatternMatcher::PatternMatcher(const std::string& pattern) : pattern_(pattern) {
	std::replace(this->pattern_.begin(), this->pattern_.end(), '\\', '/');

	this->hasPathSeparators_ = this->pattern_.find('/') != std::string::npos;
	this->hasWildcard_ = this->pattern_.find_first_of("*?") != std::string::npos;
}

bool gamegui::PatternMatcher::matches(const std::string& name, const std::filesystem::path& relativePath) const {
	if (this->pattern_.empty())
		return true;

	const std::string& subject = this->hasPathSeparators_ ? relativePath.generic_string() : name;
	return this->hasWildcard_ ? matchWildcard(this->pattern_, subject) : (this->pattern_ == subject);
}
