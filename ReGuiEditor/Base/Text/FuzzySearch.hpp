#pragma once
#include <optional>
#include <string_view>

namespace base {
	struct FuzzyScoring {
		static constexpr int SCORE_MATCH = 1;
		static constexpr int SCORE_EXACT_CASE = 1;
		static constexpr int SCORE_BOUNDARY = 8;
		static constexpr int SCORE_CONSECUTIVE = 5;

		static constexpr int PENALTY_MAX_GAP = 3;

		[[nodiscard]] static char lowerCharacter(char character);
	};

	// Score of how well `pattern` matches `text` as a fuzzy subsequence; nullopt when it does not match. An empty pattern matches everything with score 0.
	[[nodiscard]] std::optional<int> fuzzyCalculateScore(std::string_view pattern, std::string_view text);
}
