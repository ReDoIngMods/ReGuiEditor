#pragma once
#include <filesystem>
#include <string>

namespace gamegui {
	class PatternMatcher {
		std::string pattern_;

		bool hasPathSeparators_;
		bool hasWildcard_;

		[[nodiscard]] static bool matchWildcard(const std::string& pattern, const std::string& str);
	public:
		explicit PatternMatcher(const std::string& pattern);

		[[nodiscard]] bool matches(const std::string& name, const std::filesystem::path& relativePath) const;
	};
}
