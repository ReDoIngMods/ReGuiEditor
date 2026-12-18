#pragma once
#include <Base/Json/JSONValue.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace effects {
	class EffectSystem;
}

namespace platform {
	class FileSystem;
}

namespace gamegui {
	class ContainerRegistry;
	class ShapeLibrary;
	class PreviewRenderer;
}

namespace gamegui {
	enum class GuiEventType : size_t {
		Click,
		Pressed,
		Released,
		Drag,
		MouseWheel,
		TextEdit,
		TextEnter,
		Open,
		Close,
		SliderChanged,
		SliderReleased,
		ItemEndDrag,
		GridButton,
		GridItemClicked,
		DropDownChanged,

		COUNT
	};

	struct GuiEvent {
		GuiEventType type = GuiEventType::Click;
		std::string handler;

		std::string widget;
		std::string text;
		base::JSONValue data; // `onClickData`; none for other events

		int x = 0; // In view units, see JsonGuiInstance::toViewUnits
		int y = 0;

		double value = 0.0; // The position of a slider
		int containerId = 0; // The container and the slot an item was dragged out of
		int slot = 0;
	};

	using GuiEventSink = std::function<void(const GuiEvent&)>;

	struct GuiSettings {
		bool isHud = false;
		bool isInteractive = true;
		bool needsCursor = true;
		bool hidesHotbar = false;
		bool isOverlapped = true;
		bool openCloseAudio = true;
		float backgroundAlpha = 0.0f;

		std::string handleKeySetup = "Default";
		std::string name;
		std::string layer; // Empty picks one from isHud and isOverlapped

		[[nodiscard]] std::string getRootLayer() const {
			if (!this->layer.empty())
				return this->layer;

			if (this->isHud)
				return this->isOverlapped ? "LuaHudOverlapped" : "LuaHudShared";

			return this->isOverlapped ? "LuaPopupOverlapped" : "LuaPopupShared";
		}
	};

	class GuiEventQueue {
		struct Pending {
			GuiEventSink sink;
			GuiEvent event;
		};

		std::vector<GuiEventQueue::Pending> pending_;
	public:
		void push(GuiEventSink sink, GuiEvent event) { this->pending_.push_back({ std::move(sink), std::move(event) }); }

		void dispatch() {
			std::vector<GuiEventQueue::Pending> events;
			events.swap(this->pending_);

			for (const GuiEventQueue::Pending& pending : events)
				pending.sink(pending.event);
		}
	};

	// What a script sets a PreviewBox to with `setPreview`.
	enum class PreviewKind {
		Clear,
		Item,      // A uuid of an item
		Path,      // The path of a blueprint
		Blueprint, // The data of a blueprint
	};

	struct GuiContext {
		platform::FileSystem& fileSystem;
		GuiEventQueue& events;
		ContainerRegistry& containers;
		effects::EffectSystem& effects;
		ShapeLibrary& shapes;
		PreviewRenderer& previews;

		const uint32_t& canvasWidth;
		const uint32_t& canvasHeight;
	};
}
