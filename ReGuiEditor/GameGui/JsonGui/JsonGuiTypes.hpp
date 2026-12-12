#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace platform {
	class FileSystem;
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
		Close,

		COUNT
	};

	struct GuiEvent {
		GuiEventType type = GuiEventType::Click;
		std::string handler;

		std::string widget;
		std::string text;

		int x = 0;
		int y = 0;
	};

	using GuiEventSink = std::function<void(const GuiEvent&)>;

	struct GuiSettings {
		bool isHud = false;
		bool isInteractive = true;
		bool needsCursor = true;
		bool hidesHotbar = false;
		bool isOverlapped = false;
		bool openCloseAudio = true;
		float backgroundAlpha = 0.6f;

		std::string handleKeySetup;
		std::string name = "Default";
		std::string layer = "Middle";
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

	struct JsonGuiContext {
		platform::FileSystem& fileSystem;
		GuiEventQueue& events;

		const uint32_t& canvasWidth;
		const uint32_t& canvasHeight;
	};
}
