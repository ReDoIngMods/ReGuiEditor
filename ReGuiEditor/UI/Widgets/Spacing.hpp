#pragma once

namespace ui {
	// The spacing scale (a 4 px grid). Every margin, gap and padding in the editor is one of these, and the
	// style sheets in Data/Styles use the same numbers. Borders (1 px) and corner radii (2 px) are not spacing.
	constexpr int SPACE_1 = 4;
	constexpr int SPACE_2 = 8;
	constexpr int SPACE_3 = 12;
	constexpr int SPACE_4 = 16;

	// Standard heights on the same grid.
	constexpr int CONTROL_HEIGHT = 24; // inputs, buttons, tree and property rows
	constexpr int BAR_HEIGHT = 32;     // title bars and toolbars
}
