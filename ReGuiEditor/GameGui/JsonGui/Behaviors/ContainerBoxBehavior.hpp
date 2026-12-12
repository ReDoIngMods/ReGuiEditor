#pragma once
#include "../NodeBehavior.hpp"

#include <GameGui/Containers/ContainerRegistry.hpp>

#include <MyGui/MyGUI_ImageBox.h>
#include <MyGui/MyGUI_MouseButton.h>
#include <MyGui/MyGUI_Widget.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace gamegui {
	// `JsonContainerBox`: the slots of a container as a grid of item icons. Items are dragged between slots, also of other boxes, and shift-click sends them to the `DropContainerIds`.
	class ContainerBoxBehavior final : public NodeBehavior {
		struct Slot {
			MyGUI::Widget* background = nullptr;
			MyGUI::ImageBox* icon = nullptr;
			MyGUI::Widget* quantity = nullptr;
		};

		struct State {
			int containerId = -1;
			uint32_t revision = 0;
			int size = -1;
			int firstRow = 0;
			bool found = false;

			[[nodiscard]] bool operator==(const State& other) const = default;
		};

		JsonGuiInstance& gui_;
		MyGUI::Widget* widget_;

		// What `ContainerData` says.
		int containerId_ = -1;
		std::vector<int> dropIds_;
		MyGUI::IntSize itemSize_;
		MyGUI::IntPoint offset_;
		int columns_ = 0;
		int rows_ = 0;
		bool hasSlider_ = false;
		MyGUI::IntCoord sliderCoord_;
		std::string endDragHandler_;
		bool automaticTransactions_ = true;

		std::vector<Slot> slots_;
		MyGUI::Widget* sliderTrack_ = nullptr;
		MyGUI::Widget* sliderHandle_ = nullptr;
		int firstRow_ = 0;
		State shown_;
		bool hasShown_ = false;

		// The drag in progress.
		MyGUI::Widget* ghost_ = nullptr;
		int dragSlot_ = -1;

		[[nodiscard]] Container* getContainer() const;
		[[nodiscard]] int getTotalRows() const;
		[[nodiscard]] int getVisibleSlotIndex(const MyGUI::Widget* background) const;

		void rebuildSlots();
		void rebuildSlider();
		void refresh();
		void scrollTo(int row);
		void layoutSlider();
		void clearGhost();
		void endDrag(MyGUI::Widget* target);

		void onSlotPressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onSlotDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onSlotReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onSlotClick(MyGUI::Widget* sender);
		void onWheel(MyGUI::Widget* sender, int rel);
		void onSliderDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
	public:
		ContainerBoxBehavior(JsonGuiInstance& gui, MyGUI::Widget* widget) : gui_(gui), widget_(widget) {}

		void update(const base::JSONValue& node, bool force) override;
		void frame(float deltaTime) override;
		[[nodiscard]] bool consumes(std::string_view key) const override;
	};
}
