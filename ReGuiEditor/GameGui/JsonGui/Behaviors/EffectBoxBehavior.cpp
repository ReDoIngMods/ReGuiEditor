#include "EffectBoxBehavior.hpp"

#include "../JsonGuiInstance.hpp"
#include "../JsonGuiParsing.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

constexpr auto CONSUMED_KEYS = std::to_array<std::string_view>({ "Effects", "CropEffect", "CroppingWidget", "InEffectLayer" });

bool gamegui::EffectBoxBehavior::consumes(std::string_view key) const {
	return std::find(CONSUMED_KEYS.begin(), CONSUMED_KEYS.end(), key) != CONSUMED_KEYS.end();
}

void gamegui::EffectBoxBehavior::applyState(Entry& entry, const std::string& state, bool resetPlayOnce) {
	entry.isAutoPlaying = false;

	if (state == "Auto playing") {
		entry.isAutoPlaying = true;
		(void)entry.instance->start();
	} else if (state == "Auto play once") {
		if (resetPlayOnce || !entry.hasPlayedOnce)
			(void)entry.instance->start();

		entry.hasPlayedOnce = true;
	} else if (state == "Auto play off") {
		entry.instance->stop(false);
		entry.hasPlayedOnce = false;
	} else {
		entry.instance->stop(true);
		entry.hasPlayedOnce = false;
	}
}

void gamegui::EffectBoxBehavior::update(const base::JSONValue& node, bool force) {
	const base::JSONValue& effects = gamegui::JsonGui::getValue(node, "Effects");
	if (!effects.isType(base::JSONType::Array)) {
		this->entries_.clear();
		return;
	}

	const base::JSONArray& array = effects.as<base::JSONArray>();

	// The game asserts that the number of effects stays the same between renders.
	if (!this->entries_.empty() && this->entries_.size() != array.size())
		LOG_ERROR(CATEGORY_GUI, "EffectBox '{}': the number of Effects must stay the same between renders ({} before, {} now).", this->widget_->getName(), this->entries_.size(), array.size());

	if (this->entries_.size() != array.size()) {
		this->entries_.clear();
		this->entries_.resize(array.size());
	}

	const MyGUI::IntSize box = this->widget_->getSize();
	const float unit = static_cast<float>(std::max(std::min(box.width, box.height), 1));

	for (size_t index = 0; index < array.size(); ++index) {
		const base::JSONValue& item = array[index];
		Entry& entry = this->entries_[index];

		const std::string name = gamegui::JsonGui::getString(item, "Name");
		const std::string effectName = gamegui::JsonGui::getString(item, "EffectName");

		if (!entry.instance || entry.effectName != effectName) {
			entry.instance = std::make_unique<effects::EffectInstance>(this->gui_.getEffects(), this->widget_, effectName);
			entry.appliedState.clear();
		}

		entry.name = name;
		entry.effectName = effectName;

		// The offset is from the top-left of the widget, in view units; the effect itself counts from the center.
		const base::JSONValue& offset = gamegui::JsonGui::getValue(item, "Offset");
		const float offsetX = static_cast<float>(this->gui_.toPixels(static_cast<float>(gamegui::JsonGui::getNumber(offset, "x"))));
		const float offsetY = static_cast<float>(this->gui_.toPixels(static_cast<float>(gamegui::JsonGui::getNumber(offset, "y"))));
		entry.instance->setOffset(offsetX / unit, 0.0f, -offsetY / unit);

		// A render that leaves the PlayState alone does not undo what a script did.
		const std::string state = gamegui::JsonGui::getString(item, "PlayState", "Stopped");
		if (force || state != entry.appliedState) {
			entry.appliedState = state;
			this->applyState(entry, state, gamegui::JsonGui::getBool(item, "ResetPlayOnce"));
		}
	}
}

void gamegui::EffectBoxBehavior::frame(float deltaTime) {
	for (Entry& entry : this->entries_) {
		if (!entry.instance)
			continue;

		entry.instance->update(deltaTime);

		if (entry.isAutoPlaying && !entry.instance->isPlaying())
			(void)entry.instance->start();
	}
}

void gamegui::EffectBoxBehavior::start(const std::string& name) {
	for (Entry& entry : this->entries_) {
		if (entry.name == name)
			(void)entry.instance->start();
	}
}

void gamegui::EffectBoxBehavior::stop(const std::string& name, bool immediate) {
	for (Entry& entry : this->entries_) {
		if (entry.name == name) {
			entry.isAutoPlaying = false;
			entry.instance->stop(immediate);
		}
	}
}

bool gamegui::EffectBoxBehavior::isPlaying(const std::string& name) const {
	return std::any_of(this->entries_.begin(), this->entries_.end(), [&name](const Entry& entry) -> bool {
		return entry.name == name && entry.instance->isPlaying();
	});
}

bool gamegui::EffectBoxBehavior::isDone(const std::string& name) const {
	bool hasEntry = false;
	for (const Entry& entry : this->entries_) {
		if (entry.name != name)
			continue;

		if (entry.instance->isPlaying())
			return false;

		hasEntry = true;
	}

	return hasEntry;
}

effects::EffectInstance* gamegui::EffectBoxBehavior::find(const std::string& name) const {
	const auto found = std::find_if(this->entries_.begin(), this->entries_.end(), [&name](const Entry& entry) -> bool { return entry.name == name; });
	return found == this->entries_.end() ? nullptr : found->instance.get();
}
