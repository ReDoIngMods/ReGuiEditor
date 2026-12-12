#include "../NodeBehavior.hpp"

#include "ContainerBoxBehavior.hpp"
#include "EffectBoxBehavior.hpp"
#include "HyperTextBehavior.hpp"
#include "PreviewBoxBehavior.hpp"
#include "SliderBehavior.hpp"

#include <memory>
#include <string>

std::unique_ptr<gamegui::NodeBehavior> gamegui::createBehavior(JsonGuiInstance& gui, MyGUI::Widget* widget, const std::string& type) {
	if (type == "HyperTextLine")
		return std::make_unique<HyperTextBehavior>(gui, widget, false);

	if (type == "HyperTextBox")
		return std::make_unique<HyperTextBehavior>(gui, widget, true);

	if (type == "HorizontalSliderBox")
		return std::make_unique<SliderBehavior>(gui, widget);

	if (type == "JsonContainerBox")
		return std::make_unique<ContainerBoxBehavior>(gui, widget);

	if (type == "EffectBox")
		return std::make_unique<EffectBoxBehavior>(gui, widget);

	if (type == "PreviewBox")
		return std::make_unique<PreviewBoxBehavior>(gui, widget);

	return nullptr;
}
