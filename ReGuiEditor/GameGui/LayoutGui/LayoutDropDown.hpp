#pragma once
#include <MyGui/MyGUI_Button.h>
#include <MyGui/MyGUI_TextBox.h>
#include <MyGui/MyGUI_Widget.h>

#include <string>
#include <vector>

namespace gamegui {
	class LayoutGuiInstance;

	// The drop down of the options menus, which `GuiInterface:createDropDown` puts in a widget. It is drawn by the layouts of Gui/Layouts/Options.
	class LayoutDropDown final {
		static constexpr const char* COLLAPSED_LAYOUT = "$GAME_DATA/Gui/Layouts/Options/DropDown_Options_Collapsed.layout";
		static constexpr const char* EXPANDED_LAYOUT = "$GAME_DATA/Gui/Layouts/Options/DropDown_Options_Expanded.layout";
		static constexpr const char* ITEM_LAYOUT = "$GAME_DATA/Gui/Layouts/Options/DropDown_Options_Item.layout";

		static constexpr size_t NO_OPTION = static_cast<size_t>(-1);

		LayoutGuiInstance& gui_;
		MyGUI::Widget* host_;
		std::string name_;
		std::string prefix_; // The names of the widgets of the layouts start with it
		std::string handler_;
		std::vector<std::string> options_; // As the script gave them, which is also what it gets back

		MyGUI::TextBox* label_ = nullptr;
		MyGUI::Widget* list_ = nullptr; // Only while the drop down is open
		std::vector<MyGUI::Button*> rows_;
		size_t selected_ = NO_OPTION;

		[[nodiscard]] MyGUI::Widget* findPart(MyGUI::Widget* parent, const std::string& name) const;
		void open();
		void close();
		void syncRows();

		void onExpand(MyGUI::Widget* sender);
		void onRow(MyGUI::Widget* sender);
	public:
		LayoutDropDown(LayoutGuiInstance& gui, MyGUI::Widget* host, std::string name, std::string prefix, std::string handler, std::vector<std::string> options);
		~LayoutDropDown();

		LayoutDropDown(const LayoutDropDown&) = delete;
		LayoutDropDown& operator=(const LayoutDropDown&) = delete;

		// Highlights an option in the list; none when the script gave no such option. The script is not called, and the label stays.
		void select(const std::string& option);
	};
}
