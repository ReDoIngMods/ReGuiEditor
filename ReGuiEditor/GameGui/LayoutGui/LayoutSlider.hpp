#pragma once
#include <MyGui/MyGUI_MouseButton.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <functional>
#include <string>

namespace gamegui {
	// A slider that a layout draws with widgets of its own, under a host: the handle, and optionally the background, the progress bar,
	// the limiter, and containers for the step lines and the step numbers. The user drags the handle between the positions 0 and range - 1.
	class LayoutSlider final {
		static constexpr int MIN_RANGE = 2;
		static constexpr int LINE_WIDTH = 1;

		MyGUI::Widget* host_;

		MyGUI::Widget* handle_ = nullptr;
		MyGUI::Widget* background_ = nullptr;
		MyGUI::Widget* progress_ = nullptr;
		MyGUI::Widget* limiter_ = nullptr;
		MyGUI::Widget* lineContainer_ = nullptr;
		MyGUI::Widget* indexContainer_ = nullptr;

		MyGUI::IntCoord progressAnchor_;
		int limiterRight_ = 0;
		bool isInverted_ = false; // The progress runs from the handle to the right end

		int range_ = MIN_RANGE;
		int limit_ = 0; // How many positions can be picked; 0 for all of them
		int position_ = 0;
		bool isDragging_ = false;
		int dragOffset_ = 0;

		std::function<void(int)> onChanged_;

		[[nodiscard]] float getStep() const;
		[[nodiscard]] int getLastPickable() const;

		void layout();
		void updateProgress(int handleLeft);
		void rebuildMarks();
		void moveHandleTo(int mouseLeft);
		void clearChildren(MyGUI::Widget* container);

		void onHandlePressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onBackgroundPressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
	public:
		// `prefix` is what the names of the parts start with.
		LayoutSlider(MyGUI::Widget* host, const std::string& prefix);
		~LayoutSlider();

		LayoutSlider(const LayoutSlider&) = delete;
		LayoutSlider& operator=(const LayoutSlider&) = delete;

		[[nodiscard]] bool isValid() const { return this->handle_ != nullptr; }

		// Called with the new position each time the user moves the handle to another one.
		void setOnChanged(std::function<void(int)> callback) { this->onChanged_ = std::move(callback); }

		void setData(int range, int position);
		void setPosition(int position);
		void setRangeLimit(int limit);
	};
}
