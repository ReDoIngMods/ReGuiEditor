#include "FuzzySearch.hpp" // VCIC-Excluded

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <string_view>

char base::FuzzyScoring::lowerCharacter(char character) {
	return static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
}

std::optional<int> base::fuzzyCalculateScore(std::string_view pattern, std::string_view text) {
	if (pattern.empty())
		return 0;

	if (pattern.size() > text.size())
		return std::nullopt;

	size_t patternIndex = 0;
	size_t endIndex = 0;
	for (size_t textIndex = 0; textIndex < text.size(); ++textIndex) {
		if (FuzzyScoring::lowerCharacter(text[textIndex]) != FuzzyScoring::lowerCharacter(pattern[patternIndex]))
			continue;

		++patternIndex;
		if (patternIndex == pattern.size()) {
			endIndex = textIndex;
			break;
		}
	}

	if (patternIndex != pattern.size())
		return std::nullopt;

	size_t startIndex = endIndex;
	patternIndex = pattern.size();

	for (size_t textIndex = endIndex + 1; textIndex-- > 0;) {
		if (FuzzyScoring::lowerCharacter(text[textIndex]) != FuzzyScoring::lowerCharacter(pattern[patternIndex - 1]))
			continue;

		--patternIndex;
		if (patternIndex == 0) {
			startIndex = textIndex;
			break;
		}
	}

	int score = 0;
	size_t previousMatchIndex = 0;
	patternIndex = 0;

	for (size_t textIndex = startIndex; patternIndex < pattern.size(); ++textIndex) {
		if (FuzzyScoring::lowerCharacter(text[textIndex]) != FuzzyScoring::lowerCharacter(pattern[patternIndex]))
			continue;

		score += FuzzyScoring::SCORE_MATCH;
		if (text[textIndex] == pattern[patternIndex])
			score += FuzzyScoring::SCORE_EXACT_CASE;

		if (textIndex != 0) {
			const char previousChar = text[textIndex - 1];
			const char currentChar = text[textIndex];

			if (!std::isalnum(static_cast<unsigned char>(previousChar)) || (std::islower(static_cast<unsigned char>(previousChar)) && std::isupper(static_cast<unsigned char>(currentChar))))
				score += FuzzyScoring::SCORE_BOUNDARY;
		}

		if (patternIndex > 0) {
			const size_t gap = textIndex - previousMatchIndex - 1;
			score += gap == 0 ? FuzzyScoring::SCORE_CONSECUTIVE : -static_cast<int>(std::min<size_t>(gap, FuzzyScoring::PENALTY_MAX_GAP));
		}

		previousMatchIndex = textIndex;
		++patternIndex;
	}

	score -= static_cast<int>(std::min<size_t>(startIndex, FuzzyScoring::PENALTY_MAX_GAP));
	return score;
}
