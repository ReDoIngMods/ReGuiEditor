#pragma once
#include <MyGui/MyGUI_UString.h>

#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	struct FontCharset {
		bool allowAll = false;
		std::set<uint32_t> codePoints;
	};

	class FontCharsetRules {
		static constexpr auto BASELINE_RANGES = std::to_array<std::array<uint32_t, 2>>({
			{ 0x0020, 0x007E },
			{ 0x00A0, 0x00FF },
			{ 0x2013, 0x2014 },
			{ 0x2018, 0x201D },
			{ 0x2022, 0x2022 },
			{ 0x2026, 0x2026 }
		});

		struct Rule {
			bool allowAll = false;
			std::vector<std::string> literals;
			std::vector<std::string> tags;
		};

		std::unordered_map<std::string, Rule> rules_;

		[[nodiscard]] static std::string decodeXmlEntities(std::string text);
		static void addText(const MyGUI::UString& text, FontCharset& charset);
	public:
		[[nodiscard]] bool load(const std::string& path, platform::FileSystem& fileSystem);

		// Tag texts come from the language that is active when this is called.
		[[nodiscard]] FontCharset resolve(const std::string& fontName) const;
	};
}
