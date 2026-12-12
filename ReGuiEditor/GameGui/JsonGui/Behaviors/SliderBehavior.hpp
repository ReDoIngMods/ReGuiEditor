#pragma once
#include "../NodeBehavior.hpp"

#include <MyGui/MyGUI_MouseButton.h>
#include <MyGui/MyGUI_Widget.h>

#include <string>
#include <string_view>

namespace gamegui {
	// `HorizontalSliderBox`: a handle on a track, which the user drags between the positions 1 and `SliderRange`. Reports with `onSliderChanged` while it moves and `onSliderReleased` when it stops.
	// The game does not document the keys of the widget; `SliderRange`, `SliderPosition` and `SliderRangeLimit` are the names its Lua helper class uses.
	class SliderBehavior final : public NodeBehavior {
		static constexpr int DEFAULT_RANGE = 10;

		JsonGuiInstance& gui_;
		MyGUI::Widget* widget_;

		MyGUI::Widget* background_ = nullptr;
		MyGUI::Widget* progress_ = nullptr;
		MyGUI::Widget* handle_ = nullptr;

		int range_ = DEFAULT_RANGE;
		int limit_ = 0;
		int position_ = 1;
		bool isDragging_ = false;

		std::string changedHandler_;
		std::string releasedHandler_;

		void createParts();
		void layout();
		void setPositionFromMouse(int mouseLeft);
		void emit(bool released);

		void onPressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
	public:
		SliderBehavior(JsonGuiInstance& gui, MyGUI::Widget* widget) : gui_(gui), widget_(widget) {}

		void update(const base::JSONValue& node, bool force) override;
		[[nodiscard]] bool consumes(std::string_view key) const override;
	};
}
