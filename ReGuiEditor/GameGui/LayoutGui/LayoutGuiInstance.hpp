#pragma once
#include "LayoutSlider.hpp"

#include <GameGui/JsonGui/JsonGuiTypes.hpp>

#include <MyGui/MyGUI_EditBox.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

namespace base {
	struct Uuid;
}

namespace gamegui {
	// A gui of the game's older kind: the widgets of a MyGUI layout file, which a script drives by their names. It is what `sm.gui.createGuiFromLayout` makes.
	class LayoutGuiInstance {
		static constexpr const char* NAME_PREFIX = "LayoutGui";
		static constexpr const char* SLIDER_TEMPLATE = "$GAME_DATA/Gui/Layouts/Interactable/Interactable_Piston_HorizontalSlider_Indexed.layout";

		struct SliderEntry {
			std::unique_ptr<LayoutSlider> slider;
			std::string handler;
		};

		uint32_t id_;
		std::string prefix_; // Every widget name of the layout starts with it, so that two guis of one layout do not clash
		GuiSettings settings_;
		GuiContext context_;
		bool destroyOnClose_;

		MyGUI::Widget* holder_ = nullptr; // Covers the screen and holds the widgets of the layout, so that they are on a layer together
		MyGUI::Widget* dim_ = nullptr;
		bool active_ = false;
		bool hidden_ = false;

		GuiEventSink eventSink_;
		std::string closeHandler_;
		std::string openHandler_;
		std::unordered_map<const MyGUI::Widget*, std::string> buttonHandlers_;
		std::unordered_map<const MyGUI::Widget*, std::string> textEditHandlers_;
		std::unordered_map<const MyGUI::Widget*, std::string> textEnterHandlers_;
		std::unordered_map<std::string, SliderEntry> sliders_;
		int nextSliderTemplate_ = 0;

		[[nodiscard]] std::string stripPrefix(const std::string& name) const;
		void emit(GuiEventType type, const std::string& handler, const std::string& widget, std::string text = {}, double value = 0.0);

		void updateDim();
		void destroyDim();
		[[nodiscard]] LayoutSlider* findSlider(const std::string& name);

		void onClick(MyGUI::Widget* sender);
		void onEditTextChange(MyGUI::EditBox* sender);
		void onEditSelectAccept(MyGUI::EditBox* sender);
	public:
		LayoutGuiInstance(uint32_t id, GuiSettings settings, GuiContext context, bool destroyOnClose);
		~LayoutGuiInstance();

		LayoutGuiInstance(const LayoutGuiInstance&) = delete;
		LayoutGuiInstance& operator=(const LayoutGuiInstance&) = delete;

		// False if the file is not a layout or has no widgets.
		[[nodiscard]] bool load(const std::string& path);

		void setEventSink(GuiEventSink sink) { this->eventSink_ = std::move(sink); }

		void open();
		// Calls the close callback, hides the gui, and destroys it if it was made to be destroyed on close.
		void close();
		void destroy();

		[[nodiscard]] uint32_t getId() const { return this->id_; }
		[[nodiscard]] bool isActive() const { return this->active_; }
		[[nodiscard]] bool isDestroyed() const { return this->holder_ == nullptr; }
		[[nodiscard]] bool isHidden() const { return this->hidden_; }
		void setHidden(bool hidden);

		[[nodiscard]] MyGUI::Widget* findWidget(const std::string& name) const;

		void setOnCloseCallback(std::string handler) { this->closeHandler_ = std::move(handler); }
		void setOnOpenCallback(std::string handler) { this->openHandler_ = std::move(handler); }
		void clearOnCloseCallback() { this->closeHandler_.clear(); }

		// Each returns false if the gui has no widget of that name, or one of a kind that cannot do it.
		bool setText(const std::string& name, const std::string& text);
		bool setVisible(const std::string& name, bool visible);
		bool setButtonCallback(const std::string& name, std::string handler);
		bool setButtonState(const std::string& name, bool selected);
		bool setWidgetState(const std::string& name, const std::string& state);
		bool setImage(const std::string& name, const std::string& image);
		bool setIconImage(const std::string& name, const base::Uuid& item);
		bool setColour(const std::string& name, const MyGUI::Colour& colour);
		bool setTextEditCallback(const std::string& name, std::string handler);
		bool setTextEnterCallback(const std::string& name, std::string handler);
		bool setFocus(const std::string& name);

		// The widget's place on the screen, in the 720 units tall space of the scripts.
		[[nodiscard]] bool getAbsolutePosition(const std::string& name, int& x, int& y) const;

		// Sliders count their positions from 0. The widgets of a slider are those of the layout, under the widget of the name.
		bool createHorizontalSlider(const std::string& name, int range, int position, std::string handler);
		bool setSliderData(const std::string& name, int range, int position);
		bool setSliderPosition(const std::string& name, int position);
		bool setSliderRangeLimit(const std::string& name, int limit);
		bool setSliderCallback(const std::string& name, std::string handler);
	};
}
