#pragma once
#include "../NodeBehavior.hpp"

#include <Effects/EffectInstance.hpp>

#include <MyGui/MyGUI_Widget.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gamegui {
	// `EffectBox`: plays the effects of its `Effects` inside the widget. The pictures of an effect are played, see `EffectInstance`; sounds are not.
	class EffectBoxBehavior final : public NodeBehavior {
		struct Entry {
			std::string name;
			std::string effectName;
			std::string appliedState; // The `PlayState` last taken from the node
			std::unique_ptr<effects::EffectInstance> instance;
			bool isAutoPlaying = false;
			bool hasPlayedOnce = false;
		};

		JsonGuiInstance& gui_;
		MyGUI::Widget* widget_;
		std::vector<Entry> entries_;

		void applyState(Entry& entry, const std::string& state, bool resetPlayOnce);
	public:
		EffectBoxBehavior(JsonGuiInstance& gui, MyGUI::Widget* widget) : gui_(gui), widget_(widget) {}

		// Like the game's methods, these act on every entry of the name.
		void start(const std::string& name);
		void stop(const std::string& name, bool immediate);
		[[nodiscard]] bool isPlaying(const std::string& name) const;
		[[nodiscard]] bool isDone(const std::string& name) const;

		// The first entry of the name, or nullptr.
		[[nodiscard]] effects::EffectInstance* find(const std::string& name) const;

		void update(const base::JSONValue& node, bool force) override;
		void frame(float deltaTime) override;
		[[nodiscard]] bool consumes(std::string_view key) const override;
	};
}
