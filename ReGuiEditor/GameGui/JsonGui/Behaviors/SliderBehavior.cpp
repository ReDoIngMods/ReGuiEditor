#include "SliderBehavior.hpp"

#include "../JsonGuiInstance.hpp"
#include "../JsonGuiParsing.hpp"

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_SkinManager.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>


constexpr auto CONSUMED_KEYS = std::to_array<std::string_view>({ "SliderRange", "SliderPosition", "SliderRangeLimit" });

// The skins of the game's own slider, in view units.
constexpr float HANDLE_WIDTH = 28.0f;
constexpr float HANDLE_HEIGHT = 32.0f;
constexpr float TRACK_HEIGHT = 13.0f;
constexpr float TRACK_MARGIN = 4.0f;

[[nodiscard]] static std::string pickSkin(const char* preferred) {
	return MyGUI::SkinManager::getInstance().isExist(preferred) ? preferred : "WhiteSkin";
}

bool gamegui::SliderBehavior::consumes(std::string_view key) const {
	return std::find(CONSUMED_KEYS.begin(), CONSUMED_KEYS.end(), key) != CONSUMED_KEYS.end();
}

void gamegui::SliderBehavior::createParts() {
	this->background_ = this->widget_->createWidgetT("Widget", pickSkin("LargeHorizontalSliderBackground"), MyGUI::IntCoord(0, 0, 10, 10), MyGUI::Align::Default);
	this->progress_ = this->widget_->createWidgetT("Widget", pickSkin("LargeHorizontalSliderProgress"), MyGUI::IntCoord(0, 0, 10, 10), MyGUI::Align::Default);
	this->handle_ = this->widget_->createWidgetT("Button", pickSkin("LargeHorizontalSliderHandle"), MyGUI::IntCoord(0, 0, 10, 10), MyGUI::Align::Default);

	// The skins of the game do not take the colour; the fallback skin does.
	if (!MyGUI::SkinManager::getInstance().isExist("LargeHorizontalSliderBackground")) {
		this->background_->setColour(MyGUI::Colour(0.23f, 0.23f, 0.24f));
		this->progress_->setColour(MyGUI::Colour(0.99f, 0.83f, 0.06f));
		this->handle_->setColour(MyGUI::Colour(0.9f, 0.9f, 0.9f));
	}

	this->background_->setNeedMouseFocus(false);
	this->progress_->setNeedMouseFocus(false);

	for (MyGUI::Widget* part : { this->widget_, this->handle_ }) {
		part->eventMouseButtonPressed += MyGUI::newDelegate(this, &SliderBehavior::onPressed);
		part->eventMouseDrag += MyGUI::newDelegate(this, &SliderBehavior::onDrag);
		part->eventMouseButtonReleased += MyGUI::newDelegate(this, &SliderBehavior::onReleased);
	}
}

void gamegui::SliderBehavior::layout() {
	const MyGUI::IntSize size = this->widget_->getSize();
	const int handleWidth = this->gui_.toPixels(HANDLE_WIDTH);
	const int handleHeight = std::min(this->gui_.toPixels(HANDLE_HEIGHT), size.height);
	const int trackHeight = this->gui_.toPixels(TRACK_HEIGHT);
	const int margin = this->gui_.toPixels(TRACK_MARGIN);

	const int step = this->range_ > 1 ? (size.width - handleWidth) / (this->range_ - 1) : 0;
	const int handleLeft = step * (this->position_ - 1);
	const int trackTop = (size.height - trackHeight) / 2;

	this->background_->setCoord(margin, trackTop, std::max(size.width - 2 * margin, 0), trackHeight);
	this->progress_->setCoord(margin, trackTop, std::max(handleLeft + handleWidth / 2 - margin, 0), trackHeight);
	this->handle_->setCoord(handleLeft, (size.height - handleHeight) / 2, handleWidth, handleHeight);
}

void gamegui::SliderBehavior::setPositionFromMouse(int mouseLeft) {
	const MyGUI::IntSize size = this->widget_->getSize();
	const int handleWidth = this->gui_.toPixels(HANDLE_WIDTH);
	const int travel = size.width - handleWidth;
	if (travel <= 0 || this->range_ < 2)
		return;

	// The handle is centred on the mouse; the nearest step wins.
	const double fraction = static_cast<double>(mouseLeft - this->widget_->getAbsoluteLeft() - handleWidth / 2) / travel;
	int position = 1 + static_cast<int>(std::lround(fraction * (this->range_ - 1)));

	// A limit holds the handle back, as the game's slider limits what can be chosen.
	const int highest = this->limit_ > 0 ? std::min(this->limit_, this->range_) : this->range_;
	position = std::clamp(position, 1, highest);

	if (position == this->position_)
		return;

	this->position_ = position;
	this->layout();
	this->emit(false);
}

void gamegui::SliderBehavior::emit(bool released) {
	GuiEvent event;
	event.type = released ? GuiEventType::SliderReleased : GuiEventType::SliderChanged;
	event.handler = released ? this->releasedHandler_ : this->changedHandler_;
	event.widget = this->widget_->getName();
	event.value = this->position_;

	this->gui_.emitEvent(std::move(event));
}

void gamegui::SliderBehavior::onPressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;
	(void)top;

	if (id != MyGUI::MouseButton::Left)
		return;

	this->isDragging_ = true;
	this->setPositionFromMouse(left);
}

void gamegui::SliderBehavior::onDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;
	(void)top;

	if (id == MyGUI::MouseButton::Left && this->isDragging_)
		this->setPositionFromMouse(left);
}

void gamegui::SliderBehavior::onReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;
	(void)left;
	(void)top;

	if (id != MyGUI::MouseButton::Left || !this->isDragging_)
		return;

	this->isDragging_ = false;
	this->emit(true);
}

void gamegui::SliderBehavior::update(const base::JSONValue& node, bool force) {
	if (!this->handle_)
		this->createParts();

	this->changedHandler_ = gamegui::JsonGui::getString(node, "onSliderChanged");
	this->releasedHandler_ = gamegui::JsonGui::getString(node, "onSliderReleased");

	// The keys are read when they changed, so that a render of a layout that stayed the same does not take the handle back from where the user left it.
	if (force) {
		this->range_ = std::max(gamegui::JsonGui::getValue(node, "SliderRange").getOr(DEFAULT_RANGE), 2);
		this->limit_ = gamegui::JsonGui::getValue(node, "SliderRangeLimit").getOr(0);

		if (!this->isDragging_)
			this->position_ = gamegui::JsonGui::getValue(node, "SliderPosition").getOr(this->position_);
	}

	this->position_ = std::clamp(this->position_, 1, this->range_);
	this->layout();
}
