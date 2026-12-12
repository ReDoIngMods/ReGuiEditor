#pragma once
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <optional>
#include <string_view>
#include <vector>

namespace gamegui::JsonGui {
	enum class LayoutRule {
		Absolute,
		Horizontal,
		Vertical,
		Grid,
		Center,
		HorizontalRight
	};

	// Where a child sits across the direction of its parent's layout. The names are the game's: Left and Right are for Vertical layouts, Top and Bottom for Horizontal ones.
	enum class CrossAlign {
		Top,
		Left,
		Right,
		Bottom,
		Stretch,
		Centered
	};

	// Where on the screen the root is placed, and where its x and y measure from.
	enum class Anchor {
		TopLeft,
		TopCenter,
		TopRight,
		LeftCenter,
		Center,
		RightCenter,
		BottomLeft,
		BottomCenter,
		BottomRight
	};

	struct FlowItem {
		MyGUI::Widget* widget;
		MyGUI::IntPoint offset;
		CrossAlign horizontalAlign; // The place in a Horizontal layout
		CrossAlign verticalAlign;   // The place in a Vertical layout
	};

	[[nodiscard]] LayoutRule toLayoutRule(std::string_view value);

	// Empty if `value` is not one of the game's alignments.
	[[nodiscard]] std::optional<CrossAlign> toCrossAlign(std::string_view value);

	// Case-insensitive, as in the game. Empty if `value` is not an anchor.
	[[nodiscard]] std::optional<Anchor> toAnchor(std::string_view value);

	void applyAnchor(MyGUI::Widget* widget, Anchor anchor, const MyGUI::IntSize& screenSize, const MyGUI::IntPoint& offset);
	void applyLayout(MyGUI::Widget* parent, LayoutRule rule, const std::vector<FlowItem>& items, const MyGUI::IntSize& gridItemSize, const MyGUI::IntPoint& gridScrollOffset);
}
