#pragma once
#include <Base/Json/JSONValue.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <MyGui/MyGUI_Button.h>
#include <MyGui/MyGUI_DDContainer.h>
#include <MyGui/MyGUI_ItemBox.h>
#include <MyGui/MyGUI_ScrollBar.h>
#include <MyGui/MyGUI_Types.h>

#include <cstdint>
#include <string>
#include <vector>

namespace gamegui {
	struct Container;
	class ContainerRegistry;
	class LayoutGuiInstance;

	// An ItemBox of a layout that a script fills: with the slots of a container, which the user can drag between boxes, or with items of its own
	// (the recipes and ingredients of the crafting guis), each drawn by a layout the script names.
	class LayoutGrid final {
		static constexpr float CONTAINER_CELL_SIZE = 74.0f; // in view units
		static constexpr const char* CONTAINER_CELL_LAYOUT = "$GAME_DATA/Gui/Layouts/Interactable/ItemSlot.layout";

		enum class Mode {
			Container, // The cells are the slots of containerId_
			Custom     // The cells are items_; a container, if bound, is what their quantities are counted against
		};

		LayoutGuiInstance& gui_;
		MyGUI::ItemBox* box_;
		ContainerRegistry& registry_;
		std::string name_;
		std::string prefix_; // The names of the widgets of a cell start with it

		Mode mode_ = Mode::Container;
		std::vector<int> containerIds_; // In order, one after the other
		std::string cellLayout_ = CONTAINER_CELL_LAYOUT;
		MyGUI::IntSize cellSize_;
		std::vector<base::JSONValue> items_;
		std::string clickHandler_;

		MyGUI::ScrollBar* scrollBar_ = nullptr;
		size_t shownState_ = 0; // Of the containers' revisions and sizes
		size_t shownSlots_ = 0;

		// The container and slot that cell `index` shows. Null if there is none.
		[[nodiscard]] Container* resolveSlot(size_t index, int& slot) const;
		[[nodiscard]] size_t countSlots() const;
		[[nodiscard]] size_t computeState() const;
		[[nodiscard]] int countItems(const base::Uuid& uuid) const;

		[[nodiscard]] MyGUI::Widget* findPart(MyGUI::Widget* cell, const char* name) const;
		void hidePart(MyGUI::Widget* cell, const char* name) const;
		void setPartText(MyGUI::Widget* cell, const char* name, const std::string& text) const;
		void bindButtons(MyGUI::Widget* widget);

		void fillContainerCell(MyGUI::Widget* cell, size_t index) const;
		void fillCustomCell(MyGUI::Widget* cell, size_t index) const;
		void rebuild();
		void syncScrollBar();

		void onRequestCreate(MyGUI::ItemBox* sender, MyGUI::Widget* item);
		void onRequestCoord(MyGUI::ItemBox* sender, MyGUI::IntCoord& coord, bool drag);
		void onUpdate(MyGUI::ItemBox* sender, MyGUI::Widget* item, const MyGUI::IBDrawItemInfo& info);
		void onSelect(MyGUI::ItemBox* sender, size_t index);
		void onStartDrag(MyGUI::DDContainer* sender, const MyGUI::DDItemInfo& info, bool& result);
		void onRequestDrop(MyGUI::DDContainer* sender, const MyGUI::DDItemInfo& info, bool& result);
		void onDropResult(MyGUI::DDContainer* sender, const MyGUI::DDItemInfo& info, bool success);
		void onCellButton(MyGUI::Widget* sender);
		void onScroll(MyGUI::ScrollBar* sender, size_t position);
	public:
		LayoutGrid(LayoutGuiInstance& gui, MyGUI::ItemBox* box, ContainerRegistry& registry, std::string name, std::string prefix);
		~LayoutGrid();

		LayoutGrid(const LayoutGrid&) = delete;
		LayoutGrid& operator=(const LayoutGrid&) = delete;

		[[nodiscard]] MyGUI::ItemBox* getBox() const { return this->box_; }
		[[nodiscard]] bool isCustom() const { return this->mode_ == Mode::Custom; }

		// Shows the container's slots, or on a grid of items of its own counts their quantities against it.
		void bindContainers(std::vector<int> containerIds);

		// Makes the grid one of items of its own, drawn by `layout`. Sizes are in view units.
		void makeCustom(const std::string& layout, int itemWidth, int itemHeight, int itemCount);
		void setItem(int index, base::JSONValue data);
		void clear();

		void setClickHandler(std::string handler) { this->clickHandler_ = std::move(handler); }
		void setScrollBar(MyGUI::ScrollBar* bar);

		// Redraws what changed in the container since the last frame, and keeps the scroll bar in step.
		void frame();
	};
}
