#pragma once

namespace editor {
	// The grid of the MyGUI LayoutEditor: integer coordinates snap to multiples of a step, with the same rounding.
	class GridSnap {
	public:
		enum class Line {
			Closest,
			Previous, // The line before the value, or the one before the value's own line if it sits on one.
			Next      // The line after the value, even if it sits on one.
		};

		// A step below 1 means no grid: the value is returned as it is.
		[[nodiscard]] static int toGrid(int value, int step, Line line = Line::Closest);
	};
}
