#include "LayoutSlider.hpp"

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_TextBox.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

const MyGUI::Colour LINE_COLOUR(0.227f, 0.231f, 0.239f);
const MyGUI::Colour LIMIT_COLOUR(0.988f, 0.827f, 0.058f);
const MyGUI::Colour INDEX_COLOUR(0.533f, 0.533f, 0.533f);

constexpr const char* INDEX_FONT_KEY = "Font";
constexpr const char* DEFAULT_INDEX_FONT = "SM_SliderLabel";

gamegui::LayoutSlider::LayoutSlider(MyGUI::Widget* host, const std::string& prefix) : host_(host) {
	this->handle_ = host->findWidget(prefix + "Handle");
	if (!this->handle_)
		return;

	this->background_ = host->findWidget(prefix + "Background");
	this->progress_ = host->findWidget(prefix + "Progress");
	this->limiter_ = host->findWidget(prefix + "Limiter");
	this->lineContainer_ = host->findWidget(prefix + "LineContainer");
	this->indexContainer_ = host->findWidget(prefix + "IndexContainer");

	if (this->progress_) {
		this->progressAnchor_ = this->progress_->getCoord();
		this->isInverted_ = this->progressAnchor_.left > host->getWidth() / 2;
	}

	if (this->limiter_)
		this->limiterRight_ = this->limiter_->getCoord().right();

	this->handle_->eventMouseButtonPressed += MyGUI::newDelegate(this, &LayoutSlider::onHandlePressed);
	this->handle_->eventMouseDrag += MyGUI::newDelegate(this, &LayoutSlider::onDrag);
	this->handle_->eventMouseButtonReleased += MyGUI::newDelegate(this, &LayoutSlider::onReleased);

	if (this->background_) {
		this->background_->eventMouseButtonPressed += MyGUI::newDelegate(this, &LayoutSlider::onBackgroundPressed);
		this->background_->eventMouseDrag += MyGUI::newDelegate(this, &LayoutSlider::onDrag);
		this->background_->eventMouseButtonReleased += MyGUI::newDelegate(this, &LayoutSlider::onReleased);
	}

	this->rebuildMarks();
	this->layout();
}

gamegui::LayoutSlider::~LayoutSlider() {
	if (!this->handle_)
		return;

	this->handle_->eventMouseButtonPressed -= MyGUI::newDelegate(this, &LayoutSlider::onHandlePressed);
	this->handle_->eventMouseDrag -= MyGUI::newDelegate(this, &LayoutSlider::onDrag);
	this->handle_->eventMouseButtonReleased -= MyGUI::newDelegate(this, &LayoutSlider::onReleased);

	if (this->background_) {
		this->background_->eventMouseButtonPressed -= MyGUI::newDelegate(this, &LayoutSlider::onBackgroundPressed);
		this->background_->eventMouseDrag -= MyGUI::newDelegate(this, &LayoutSlider::onDrag);
		this->background_->eventMouseButtonReleased -= MyGUI::newDelegate(this, &LayoutSlider::onReleased);
	}
}

float gamegui::LayoutSlider::getStep() const {
	return static_cast<float>(this->host_->getWidth() - this->handle_->getWidth()) / static_cast<float>(this->range_ - 1);
}

int gamegui::LayoutSlider::getLastPickable() const {
	return (this->limit_ < 1 ? this->range_ : this->limit_) - 1;
}

void gamegui::LayoutSlider::clearChildren(MyGUI::Widget* container) {
	while (container->getChildCount() > 0)
		MyGUI::Gui::getInstance().destroyWidget(container->getChildAt(0));
}

void gamegui::LayoutSlider::updateProgress(int handleLeft) {
	if (!this->progress_)
		return;

	if (this->isInverted_) {
		const int left = handleLeft + this->handle_->getWidth() / 2;
		this->progress_->setCoord(left, this->progressAnchor_.top, std::max(this->progressAnchor_.right() - left, 0), this->progressAnchor_.height);
	} else {
		this->progress_->setCoord(this->progressAnchor_.left, this->progressAnchor_.top, std::max(this->progressAnchor_.left + handleLeft, 0), this->progressAnchor_.height);
	}
}

void gamegui::LayoutSlider::rebuildMarks() {
	const float step = this->getStep();
	const bool isLimited = this->limit_ > 0 && this->limit_ < this->range_;
	const int limitIndex = isLimited ? this->limit_ : this->range_;
	const int handleHalfWidth = this->handle_->getWidth() / 2;

	if (this->lineContainer_) {
		this->clearChildren(this->lineContainer_);

		for (int index = 0; index < this->range_; ++index) {
			const int left = static_cast<int>(std::lround(index * step + handleHalfWidth - LINE_WIDTH / 2.0f));

			MyGUI::Widget* line = this->lineContainer_->createWidgetT("Widget", "WhiteSkin", MyGUI::IntCoord(left, 0, LINE_WIDTH, this->lineContainer_->getHeight()), MyGUI::Align::Default);
			line->setNeedMouseFocus(false);
			line->setNeedKeyFocus(false);
			line->setColour(isLimited && index + 1 == limitIndex ? LIMIT_COLOUR : LINE_COLOUR);
		}
	}

	if (this->indexContainer_) {
		this->clearChildren(this->indexContainer_);

		std::string font = this->indexContainer_->getUserString(INDEX_FONT_KEY);
		if (font.empty())
			font = DEFAULT_INDEX_FONT;

		const int width = std::max(static_cast<int>(step), 1);
		for (int index = 0; index < this->range_; ++index) {
			const int left = static_cast<int>(std::lround(index * step + handleHalfWidth)) - width / 2;

			MyGUI::Widget* widget = this->indexContainer_->createWidgetT("TextBox", "TextBox", MyGUI::IntCoord(left, 0, width, this->indexContainer_->getHeight()), MyGUI::Align::Default);
			widget->setNeedMouseFocus(false);
			widget->setNeedKeyFocus(false);

			if (MyGUI::TextBox* text = widget->castType<MyGUI::TextBox>(false)) {
				text->setFontName(font);
				text->setTextAlign(MyGUI::Align::Center);
				text->setTextColour(isLimited && index + 1 == limitIndex ? LIMIT_COLOUR : INDEX_COLOUR);
				text->setCaption(std::to_string(index + 1));
			}
		}
	}
}

void gamegui::LayoutSlider::layout() {
	const float step = this->getStep();
	const int handleLeft = static_cast<int>(std::lround(step * static_cast<float>(this->position_)));

	this->handle_->setPosition(handleLeft, this->handle_->getTop());
	this->updateProgress(handleLeft);

	if (this->limiter_) {
		const bool isLimited = this->limit_ > 0 && this->limit_ < this->range_;
		this->limiter_->setVisible(isLimited);

		if (isLimited) {
			const int size = static_cast<int>(std::lround(static_cast<float>(this->range_ - this->limit_) * step));
			this->limiter_->setCoord(this->limiterRight_ - size, this->limiter_->getTop(), size, this->limiter_->getHeight());
		}
	}
}

void gamegui::LayoutSlider::moveHandleTo(int mouseLeft) {
	const float step = this->getStep();
	if (step <= 0.0f)
		return;

	const float local = static_cast<float>(mouseLeft - this->host_->getAbsoluteLeft() - this->dragOffset_);
	const float clamped = std::clamp(local, 0.0f, step * static_cast<float>(this->getLastPickable()));

	const int handleLeft = static_cast<int>(std::lround(clamped));
	this->handle_->setPosition(handleLeft, this->handle_->getTop());
	this->updateProgress(handleLeft);

	const int position = static_cast<int>(std::lround(clamped / step));
	if (position == this->position_)
		return;

	this->position_ = position;
	if (this->onChanged_)
		this->onChanged_(position);
}

void gamegui::LayoutSlider::setData(int range, int position) {
	this->range_ = std::max(range, MIN_RANGE);
	this->limit_ = std::min(this->limit_, this->range_);
	this->position_ = std::clamp(position, 0, this->getLastPickable());

	this->rebuildMarks();
	this->layout();
}

void gamegui::LayoutSlider::setPosition(int position) {
	// The user holds the handle; it goes where the mouse is.
	if (this->isDragging_)
		return;

	this->position_ = std::clamp(position, 0, this->getLastPickable());
	this->layout();
}

void gamegui::LayoutSlider::setRangeLimit(int limit) {
	this->limit_ = std::clamp(limit, 0, this->range_);
	this->position_ = std::min(this->position_, this->getLastPickable());

	this->rebuildMarks();
	this->layout();
}

void gamegui::LayoutSlider::onHandlePressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;
	(void)top;

	if (id != MyGUI::MouseButton::Left)
		return;

	this->isDragging_ = true;
	this->dragOffset_ = left - this->handle_->getAbsoluteLeft();
}

void gamegui::LayoutSlider::onBackgroundPressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;
	(void)top;

	if (id != MyGUI::MouseButton::Left)
		return;

	// A press on the track takes the handle there, by its middle.
	this->isDragging_ = true;
	this->dragOffset_ = this->handle_->getWidth() / 2;
	this->moveHandleTo(left);
}

void gamegui::LayoutSlider::onDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;
	(void)top;

	if (id == MyGUI::MouseButton::Left && this->isDragging_)
		this->moveHandleTo(left);
}

void gamegui::LayoutSlider::onReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	(void)sender;
	(void)left;
	(void)top;

	if (id != MyGUI::MouseButton::Left || !this->isDragging_)
		return;

	this->isDragging_ = false;

	// The handle settles on the position it was dropped at.
	this->layout();
}
