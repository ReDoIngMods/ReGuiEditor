#pragma once
#include <Base/Json/JSONValue.hpp>

#include <memory>
#include <string>
#include <string_view>

namespace MyGUI {
	class Widget;
}

namespace gamegui {
	class JsonGuiInstance;

	// What a widget type of the game does beyond what MyGUI's properties do: it builds its own children and reacts to input.
	// One lives as long as the widget of its node.
	class NodeBehavior {
	public:
		virtual ~NodeBehavior() = default;

		// Called with the node of every render, after the node's properties were applied. `force` is set when the node was applied again whole.
		virtual void update(const base::JSONValue& node, bool force) = 0;

		virtual void frame(float deltaTime) { (void)deltaTime; }

		// The keys of the node that are the behavior's and not MyGUI properties.
		[[nodiscard]] virtual bool consumes(std::string_view key) const {
			(void)key;
			return false;
		}
	};

	// Null for a type that is a plain widget.
	[[nodiscard]] std::unique_ptr<NodeBehavior> createBehavior(JsonGuiInstance& gui, MyGUI::Widget* widget, const std::string& type);
}
