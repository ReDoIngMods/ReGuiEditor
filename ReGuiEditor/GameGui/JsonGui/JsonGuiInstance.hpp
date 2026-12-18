#pragma once
#include "JsonGuiLayout.hpp"
#include "JsonGuiTypes.hpp"
#include "NodeBehavior.hpp"

#include <Base/Json/JSONValue.hpp>

#include <MyGui/MyGUI_EditBox.h>
#include <MyGui/MyGUI_MouseButton.h>
#include <MyGui/MyGUI_Widget.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gamegui {
	// The widget of one node of the layout, and what was applied to it. The tree of these is what a render updates, as WidgetDOM does in the game.
	struct JsonDomNode {
		MyGUI::Widget* widget = nullptr;

		std::string type;
		std::string skin;
		std::string name;
		bool isPopup = false;

		size_t hash = 0;           // Of everything that was applied to the widget
		MyGUI::IntPoint offset;    // Where the node puts the widget, before a layout moves it
		JsonGui::LayoutRule layoutRule = JsonGui::LayoutRule::Absolute;
		JsonGui::CrossAlign horizontalAlign = JsonGui::CrossAlign::Centered;
		JsonGui::CrossAlign verticalAlign = JsonGui::CrossAlign::Left;

		std::array<bool, static_cast<size_t>(GuiEventType::COUNT)> isBound{};
		bool isSoundBound = false;       // A Button has the delegates that play its click and focus sounds
		bool isForwardingScroll = false; // The widget has the delegate that hands the wheel to a NeedScroll widget above it
		std::unique_ptr<NodeBehavior> behavior;

		std::vector<std::unique_ptr<JsonDomNode>> children; // In the order of `Childs`; a node that failed to build is empty
	};

	class JsonGuiInstance {
		static constexpr int MAX_DEPTH = 16;

		struct WidgetEvents {
			std::string name;
			std::array<std::string, static_cast<size_t>(GuiEventType::COUNT)> handlers;
			base::JSONValue clickData;
			std::string clickEffect; // The effect a Button plays when it is clicked and when the mouse enters it; empty for none
			std::string focusEffect;
		};

		uint32_t id_;
		GuiSettings settings_;
		GuiContext context_;

		std::unique_ptr<JsonDomNode> rootNode_;
		MyGUI::Widget* root_ = nullptr;
		MyGUI::Widget* dim_ = nullptr; // Darkens what is behind the gui, see `backgroundAlpha`
		bool active_ = false;
		bool hidden_ = false;

		// The expansions of SubLayout and Hotbar nodes of the render in progress.
		std::deque<base::JSONValue> expansions_;

		GuiEventSink eventSink_;
		std::unordered_map<MyGUI::Widget*, JsonGuiInstance::WidgetEvents> widgetEvents_;
		std::unordered_map<MyGUI::Widget*, MyGUI::Widget*> scrollOwners_; // A widget under a NeedScroll widget, and that widget

		std::string closeHandler_;
		std::string openHandler_;
		std::string rootName_;
		bool closeCallbackCleared_ = false;

		// The node a render works on: the node itself, or what a SubLayout or a root with a Hotbar turns into. Null if there is none.
		[[nodiscard]] const base::JSONValue* resolveNode(const base::JSONValue& node, bool isRoot, int depth);
		[[nodiscard]] const base::JSONValue* expandSubLayout(const base::JSONValue& node);
		[[nodiscard]] const base::JSONValue* expandHotbar(const base::JSONValue& node);

		[[nodiscard]] MyGUI::Widget* createWidget(MyGUI::Widget* parent, const std::string& layer, const std::string& type, const std::string& skin, const MyGUI::IntCoord& coord, const std::string& name) const;

		// Brings the widget of `slot` and everything below it in line with `node`, making what is missing and removing what is gone.
		// False if `node` gives no widget, and the slot is empty.
		bool syncNode(std::unique_ptr<JsonDomNode>& slot, const base::JSONValue& node, MyGUI::Widget* parent, int depth, bool force, MyGUI::Widget* scrollOwner);
		void syncChildren(JsonDomNode& dom, const base::JSONValue& node, int depth, bool force, MyGUI::Widget* scrollOwner);
		void syncEvents(JsonDomNode& dom, const base::JSONValue& node, bool isRoot);
		void syncLayout(JsonDomNode& dom, const base::JSONValue& node);

		void applyProperties(JsonDomNode& dom, const base::JSONValue& node);
		[[nodiscard]] size_t computeHash(const base::JSONValue& node, const MyGUI::IntCoord& coord, bool isRoot) const;

		void destroyNode(JsonDomNode& dom);
		void destroyAll();
		void updateDim();

		void frameNode(JsonDomNode& dom, float deltaTime);
		void onFrameStart(float deltaTime);

		void bindEvent(JsonDomNode& dom, const std::string& name, std::string_view key, const base::JSONValue& value, const base::JSONValue* clickData, bool isRoot);
		void queueEvent(MyGUI::Widget* sender, GuiEventType type, int x = 0, int y = 0, std::string text = {});

		void onSoundClick(MyGUI::Widget* sender);
		void onSoundFocus(MyGUI::Widget* sender, MyGUI::Widget* previous);
		void onMouseClick(MyGUI::Widget* sender);
		void onMousePressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onMouseReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onMouseDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id);
		void onMouseWheel(MyGUI::Widget* sender, int rel);
		void onScrollForward(MyGUI::Widget* sender, int rel);

		void onEditTextChange(MyGUI::EditBox* sender);
		void onEditSelectAccept(MyGUI::EditBox* sender);
	public:
		JsonGuiInstance(uint32_t id, GuiSettings settings, GuiContext context);
		~JsonGuiInstance();

		JsonGuiInstance(const JsonGuiInstance&) = delete;
		JsonGuiInstance(JsonGuiInstance&&) = delete;
		JsonGuiInstance& operator=(JsonGuiInstance&) = delete;
		JsonGuiInstance& operator=(JsonGuiInstance&&) = delete;

		// Brings the widgets in line with the document; only what changed is applied again, unless `force` is set. The first document that is not empty opens the gui.
		// False if nothing was built.
		bool render(const base::JSONValue& document, bool force = false);

		// Calls the root's `onClose` unless it was cleared. Does nothing if the gui is not open.
		void close();

		void setHidden(bool hidden);

		void setEventSink(GuiEventSink sink) {
			this->eventSink_ = std::move(sink);
		}

		void clearOnCloseCallback() {
			this->closeCallbackCleared_ = true;
			this->closeHandler_.clear();
		}

		[[nodiscard]] uint32_t getId() const { return this->id_; }
		[[nodiscard]] bool isActive() const { return this->active_; }
		[[nodiscard]] bool isHidden() const { return this->hidden_; }
		[[nodiscard]] const GuiSettings& getSettings() const { return this->settings_; }
		[[nodiscard]] ContainerRegistry& getContainers() const { return this->context_.containers; }
		[[nodiscard]] platform::FileSystem& getFileSystem() const { return this->context_.fileSystem; }
		[[nodiscard]] effects::EffectSystem& getEffects() const { return this->context_.effects; }
		[[nodiscard]] ShapeLibrary& getShapes() const { return this->context_.shapes; }
		[[nodiscard]] PreviewRenderer& getPreviews() const { return this->context_.previews; }

		// A layout is 720 units tall whatever the size of the screen. Both conversions truncate, as the game does.
		[[nodiscard]] int toPixels(float units) const;
		[[nodiscard]] int toViewUnits(int pixels) const;

		// For a widget type that reports to the script: queues a call of the handler, if there is one.
		void emitEvent(GuiEvent event);

		[[nodiscard]] MyGUI::Widget* findWidget(const std::string& name) const;

		// The behavior of the widget's node, or nullptr if the widget has none.
		[[nodiscard]] NodeBehavior* findBehavior(const MyGUI::Widget* widget) const;

		// The widget below the root that `names` leads to: the root's name, then the name of a child of it, and so on. nullptr if there is none.
		[[nodiscard]] MyGUI::Widget* findWidgetByPath(const std::vector<std::string>& names) const;

		// The names from the root down to the topmost widget at this point of the render target, or empty if the point is outside the root.
		[[nodiscard]] std::vector<std::string> findPathAt(const MyGUI::IntPoint& point) const;

		static void registerWidgetFactories();
		static void registerOverlayShader();
	};
}
