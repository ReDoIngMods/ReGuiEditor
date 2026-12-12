#pragma once
#include "../NodeBehavior.hpp"

#include <MyGui/MyGUI_Widget.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace gamegui {
	// `HyperTextLine` and `HyperTextBox`: a caption with <p color="r g b a" textShadow="true">text</p> and <img width=24 height=24 bg=...>name</img> in it.
	// The text and the images are children of the widget, laid out one after the other; a box wraps them, a line keeps them on one line.
	class HyperTextBehavior final : public NodeBehavior {
		struct Style {
			std::string color;
			bool hasShadow = false;
		};

		struct Segment {
			bool isImage = false;
			std::string text; // The text, or the name of the image
			Style style;
			int width = 0;    // Of an image, in view units
			int height = 0;
			std::string background;
		};

		struct Part {
			MyGUI::Widget* widget = nullptr;
			int width = 0;
			int height = 0;
			bool isLineBreak = false;
		};

		JsonGuiInstance& gui_;
		MyGUI::Widget* widget_;
		bool isBox_;

		size_t builtHash_ = 0;
		bool hasBuilt_ = false;
		std::vector<MyGUI::Widget*> parts_;

		[[nodiscard]] static std::vector<Segment> parse(std::string_view caption, const Style& base);
		[[nodiscard]] MyGUI::Widget* createText(const std::string& text, const Style& style, const base::JSONValue& node, int& width, int& height);
		[[nodiscard]] MyGUI::Widget* createImage(const Segment& segment, int& width, int& height);
		void clear();
	public:
		HyperTextBehavior(JsonGuiInstance& gui, MyGUI::Widget* widget, bool isBox) : gui_(gui), widget_(widget), isBox_(isBox) {}

		void update(const base::JSONValue& node, bool force) override;
		[[nodiscard]] bool consumes(std::string_view key) const override;
	};
}
