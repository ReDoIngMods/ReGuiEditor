#pragma once
#include "JsonGuiTypes.hpp"

#include <Base/Json/JSONValue.hpp>

#include <MyGui/MyGUI_EditBox.h>
#include <MyGui/MyGUI_MouseButton.h>
#include <MyGui/MyGUI_Widget.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gamegui {
	class JsonGuiInstance {
		struct WidgetEvents {
			std::string name;
			std::array<std::string, static_cast<size_t>(GuiEventType::COUNT)> handlers;
		};

		GuiSettings settings_;
		JsonGuiContext context_;

		MyGUI::Widget* root_ = nullptr;
		bool active_ = false;
		bool hidden_ = false;

		GuiEventSink eventSink_;
		std::unordered_map<MyGUI::Widget*, JsonGuiInstance::WidgetEvents> widgetEvents_;

		std::string closeHandler_;
		std::string rootName_;
		bool closeCallbackCleared_ = false;

		[[nodiscard]] MyGUI::Widget* build(const base::JSONValue& node, MyGUI::Widget* parent, int depth);
		[[nodiscard]] bool loadSubLayout(const std::string& path, int depth, base::JSONValue& output) const;
		void destroyRoot();

		void bindEvent(MyGUI::Widget* widget, const std::string& name, std::string_view key, const base::JSONValue& value, bool isRoot);
		void queueEvent(MyGUI::Widget* sender, GuiEventType type, int x = 0, int y = 0, std::string text = {});

		void onMouseClick(MyGUI::Widget* sender);
		void onMousePressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onMouseReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onMouseDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onMouseWheel(MyGUI::Widget* sender, int rel);

		void onEditTextChange(MyGUI::EditBox* sender);
		void onEditSelectAccept(MyGUI::EditBox* sender);
	public:
		JsonGuiInstance(GuiSettings settings, JsonGuiContext context) : settings_(std::move(settings)), context_(context) { }
		~JsonGuiInstance() { this->destroyRoot(); }

		JsonGuiInstance(const JsonGuiInstance&) = delete;
		JsonGuiInstance(JsonGuiInstance&&) = delete;
		JsonGuiInstance& operator=(JsonGuiInstance&) = delete;
		JsonGuiInstance& operator=(JsonGuiInstance&&) = delete;

		bool render(const base::JSONValue& document);
		void close();

		void closeByUser();

		void setHidden(bool hidden);

		void setEventSink(GuiEventSink sink) {
			this->eventSink_ = std::move(sink);
		}

		void clearOnCloseCallback() {
			this->closeCallbackCleared_ = true;
			this->closeHandler_.clear();
		}

		[[nodiscard]] bool isActive() const { return this->active_; }
		[[nodiscard]] bool isHidden() const { return this->hidden_; }
		[[nodiscard]] const GuiSettings& getSettings() const { return this->settings_; }

		[[nodiscard]] MyGUI::Widget* findWidget(const std::string& name) const;

		// The widget below the root that `names` leads to: the root's name, then the name of a child of it, and so on. nullptr if there is none.
		[[nodiscard]] MyGUI::Widget* findWidgetByPath(const std::vector<std::string>& names) const;

		// The names from the root down to the topmost widget at this point of the render target, or empty if the point is outside the root.
		[[nodiscard]] std::vector<std::string> findPathAt(const MyGUI::IntPoint& point) const;

		static void registerWidgetFactories();
		static void registerOverlayShader();
	};
}
