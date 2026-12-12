#include "LayoutDropDown.hpp"

#include "LayoutGuiInstance.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_LanguageManager.h>
#include <MyGui/MyGUI_LayoutManager.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

// Where the parts of the layouts sit, as fractions of the width and of the height of the drop down.
constexpr float LABEL_LEFT = 0.0138889f;
constexpr float LABEL_TOP = 0.117647f;
constexpr float LABEL_WIDTH = 0.881944f;
constexpr float LABEL_HEIGHT = 0.764706f;
constexpr float BUTTON_LEFT = 0.892361f;
constexpr float BUTTON_WIDTH = 0.104167f;
constexpr float LIST_LEFT = 0.0208333f;
constexpr float LIST_WIDTH = 0.958333f;
constexpr float VALUE_LEFT = 0.0505415f;
constexpr float VALUE_WIDTH = 0.606498f;

MyGUI::Widget* gamegui::LayoutDropDown::findPart(MyGUI::Widget* parent, const std::string& name) const {
	return parent->findWidget(this->prefix_ + name);
}

gamegui::LayoutDropDown::LayoutDropDown(LayoutGuiInstance& gui, MyGUI::Widget* host, std::string name, std::string prefix, std::string handler, std::vector<std::string> options) :
	gui_(gui),
	host_(host),
	name_(std::move(name)),
	prefix_(std::move(prefix)),
	handler_(std::move(handler)),
	options_(std::move(options)) {

	(void)MyGUI::LayoutManager::getInstance().loadLayout(COLLAPSED_LAYOUT, this->prefix_, this->host_);

	if (MyGUI::Widget* label = this->findPart(this->host_, "SelectedValue"))
		this->label_ = label->castType<MyGUI::TextBox>(false);

	if (MyGUI::Widget* expand = this->findPart(this->host_, "Expand"))
		expand->castType<MyGUI::Button>()->eventMouseButtonClick += MyGUI::newDelegate(this, &LayoutDropDown::onExpand);
}

gamegui::LayoutDropDown::~LayoutDropDown() {
	this->close();
}

void gamegui::LayoutDropDown::open() {
	if (this->list_)
		return;

	// The list goes over the widgets next to the drop down, so it belongs to the widget that holds them all.
	MyGUI::Widget* root = this->host_;
	while (root->getParent())
		root = root->getParent();

	const MyGUI::IntCoord place = this->host_->getAbsoluteCoord();
	const int width = place.width;
	const int height = place.height;
	const int rowHeight = height;
	const int padding = std::max(height / 6, 2);
	const int rowsHeight = static_cast<int>(this->options_.size()) * rowHeight;
	const int listHeight = rowsHeight + 2 * padding;

	const MyGUI::VectorWidgetPtr widgets = MyGUI::LayoutManager::getInstance().loadLayout(EXPANDED_LAYOUT, this->prefix_ + "Open_", root);
	if (widgets.empty())
		return;

	MyGUI::Widget* panel = widgets.front();
	const std::string prefix = this->prefix_ + "Open_";
	panel->setCoord(place.left - root->getAbsoluteLeft(), place.top - root->getAbsoluteTop(), width, height + listHeight);
	this->list_ = panel;

	// The header is the drop down as it looks closed; the list hangs below it.
	MyGUI::Widget* header = panel->getChildAt(0);
	MyGUI::Widget* background = panel->getChildAt(1);
	header->setCoord(0, 0, width, height);
	background->setCoord(0, height, width, listHeight);

	if (MyGUI::Widget* value = panel->findWidget(prefix + "SelectedValue")) {
		value->setCoord(static_cast<int>(width * LABEL_LEFT), static_cast<int>(height * LABEL_TOP), static_cast<int>(width * LABEL_WIDTH), static_cast<int>(height * LABEL_HEIGHT));
		if (MyGUI::TextBox* text = value->castType<MyGUI::TextBox>(false); text && this->label_)
			text->setCaption(this->label_->getCaption());
	}

	if (MyGUI::Widget* collapse = panel->findWidget(prefix + "Expand")) {
		collapse->setCoord(static_cast<int>(width * BUTTON_LEFT), 0, static_cast<int>(width * BUTTON_WIDTH), height);
		collapse->castType<MyGUI::Button>()->eventMouseButtonClick += MyGUI::newDelegate(this, &LayoutDropDown::onExpand);
	}

	MyGUI::Widget* items = panel->findWidget(prefix + "Items");
	if (!items)
		return;

	const int itemsWidth = static_cast<int>(width * LIST_WIDTH);
	items->setCoord(static_cast<int>(width * LIST_LEFT), padding, itemsWidth, rowsHeight);

	for (size_t index = 0; index < this->options_.size(); ++index) {
		const std::string rowPrefix = prefix + "Row" + std::to_string(index) + "_";
		(void)MyGUI::LayoutManager::getInstance().loadLayout(ITEM_LAYOUT, rowPrefix, items);

		MyGUI::Widget* row = items->findWidget(rowPrefix + "Background");
		if (!row)
			continue;

		row->setCoord(0, static_cast<int>(index) * rowHeight, itemsWidth, rowHeight);
		if (MyGUI::Button* button = row->castType<MyGUI::Button>(false)) {
			button->eventMouseButtonClick += MyGUI::newDelegate(this, &LayoutDropDown::onRow);
			this->rows_.push_back(button);
		}

		if (MyGUI::Widget* value = row->findWidget(rowPrefix + "Value")) {
			value->setCoord(static_cast<int>(itemsWidth * VALUE_LEFT), 0, static_cast<int>(itemsWidth * VALUE_WIDTH), rowHeight);
			if (MyGUI::TextBox* text = value->castType<MyGUI::TextBox>(false))
				text->setCaption(MyGUI::LanguageManager::getInstance().replaceTags(this->options_[index]));
		}

		// The column next to the value is for the options menus; a drop down of a script leaves it empty.
		if (MyGUI::Widget* additional = row->findWidget(rowPrefix + "Additional")) {
			if (MyGUI::TextBox* text = additional->castType<MyGUI::TextBox>(false))
				text->setCaption({});
		}
	}

	this->syncRows();
}

void gamegui::LayoutDropDown::close() {
	if (!this->list_)
		return;

	this->rows_.clear();
	MyGUI::Gui::getInstance().destroyWidget(this->list_);
	this->list_ = nullptr;
}

void gamegui::LayoutDropDown::syncRows() {
	for (size_t index = 0; index < this->rows_.size(); ++index)
		this->rows_[index]->setStateSelected(index == this->selected_);
}

void gamegui::LayoutDropDown::onExpand(MyGUI::Widget* sender) {
	(void)sender;

	if (this->list_)
		this->close();
	else
		this->open();
}

void gamegui::LayoutDropDown::onRow(MyGUI::Widget* sender) {
	const auto found = std::find(this->rows_.begin(), this->rows_.end(), sender);
	if (found == this->rows_.end())
		return;

	const size_t index = static_cast<size_t>(found - this->rows_.begin());
	this->selected_ = index;

	if (this->label_)
		this->label_->setCaption(MyGUI::LanguageManager::getInstance().replaceTags(this->options_[index]));

	this->close();
	this->gui_.emitDropDownChanged(this->handler_, this->name_, this->options_[index]);
}

void gamegui::LayoutDropDown::select(const std::string& option) {
	const auto found = std::find(this->options_.begin(), this->options_.end(), option);
	this->selected_ = found == this->options_.end() ? NO_OPTION : static_cast<size_t>(found - this->options_.begin());
	this->syncRows();
}
