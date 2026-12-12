#pragma once
#include <Base/Json/JSONValue.hpp>
#include <Base/Uuid/Uuid.hpp>

#include <MyGui/MyGUI_Button.h>
#include <MyGui/MyGUI_DDContainer.h>
#include <MyGui/MyGUI_ItemBox.h>
#include <MyGui/MyGUI_Types.h>

#include <cstdint>
#include <string>
#include <vector>

namespace gamegui {
	struct Container;
	class ContainerRegistry;
	class LayoutGuiInstance;

	// An ItemBox of a layout that a script fills with items of its own (the recipes and ingredients of the crafting guis), each drawn by a layout the script names.
	// A layout gui never shows the slots of a container: the containers are what the quantities of the items are counted against.
	class LayoutGrid final {
		LayoutGuiInstance& gui_;
		MyGUI::ItemBox* box_;
		ContainerRegistry& registry_;
		std::string name_;
		std::string prefix_; // The names of the widgets of a cell start with it

		std::vector<int> containerIds_;
		std::string cellLayout_;
		MyGUI::IntSize cellSize_;
		std::vector<base::JSONValue> items_;
		std::string clickHandler_;

		size_t shownState_ = 0; // Of the containers' revisions and sizes

		[[nodiscard]] size_t computeState() const;
		[[nodiscard]] int countItems(const base::Uuid& uuid) const;

		[[nodiscard]] MyGUI::Widget* findPart(MyGUI::Widget* cell, const char* name) const;
		void hidePart(MyGUI::Widget* cell, const char* name) const;
		void setPartText(MyGUI::Widget* cell, const char* name, const std::string& text) const;
		void bindButtons(MyGUI::Widget* widget);

		void fillCustomCell(MyGUI::Widget* cell, size_t index) const;
		void rebuild();

		void onRequestCreate(MyGUI::ItemBox* sender, MyGUI::Widget* item);
		void onRequestCoord(MyGUI::ItemBox* sender, MyGUI::IntCoord& coord, bool drag);
		void onUpdate(MyGUI::ItemBox* sender, MyGUI::Widget* item, const MyGUI::IBDrawItemInfo& info);
		void onSelect(MyGUI::ItemBox* sender, size_t index);
		void onCellButton(MyGUI::Widget* sender);
	public:
		LayoutGrid(LayoutGuiInstance& gui, MyGUI::ItemBox* box, ContainerRegistry& registry, std::string name, std::string prefix);
		~LayoutGrid();

		LayoutGrid(const LayoutGrid&) = delete;
		LayoutGrid& operator=(const LayoutGrid&) = delete;

		[[nodiscard]] MyGUI::ItemBox* getBox() const { return this->box_; }

		// What the quantities of the items are counted against.
		void bindContainers(std::vector<int> containerIds);

		// Makes the grid one of items of its own, drawn by `layout`. Sizes are in view units.
		void makeCustom(const std::string& layout, int itemWidth, int itemHeight, int itemCount);
		void setItem(int index, base::JSONValue data);
		void clear();

		void setClickHandler(std::string handler) { this->clickHandler_ = std::move(handler); }

		// Redraws the counts when a container changed since the last frame.
		void frame();
	};
}
