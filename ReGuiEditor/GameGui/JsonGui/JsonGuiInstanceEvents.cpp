#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "JsonGuiInstance.hpp"

#include "JsonGuiParsing.hpp"
#include <GameGui/Effects/EffectLibrary.hpp>
#include "JsonGuiTypes.hpp"

#include <Base/Json/JSONValue.hpp>

#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_EditBox.h>
#include <MyGui/MyGUI_MouseButton.h>
#include <MyGui/MyGUI_Widget.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>


void gamegui::JsonGuiInstance::bindEvent(JsonDomNode& dom, const std::string& name, std::string_view key, const base::JSONValue& value, const base::JSONValue* clickData, bool isRoot) {
	MyGUI::Widget* widget = dom.widget;
	const std::string* handler = value.get<std::string>();
	if (!handler || handler->empty()) {
		LOG_WARNING(CATEGORY_GUI, "JsonGui: event '{}' of widget '{}' must be the name of a Lua function.", key, name);
		return;
	}

	if (key == "onClose" || key == "onOpen") {
		if (!isRoot) {
			LOG_WARNING(CATEGORY_GUI, "JsonGui: '{}' is only supported on the root widget (found on '{}').", key, name);
			return;
		}

		this->rootName_ = name;
		if (key == "onOpen")
			this->openHandler_ = *handler;
		else if (!this->closeCallbackCleared_)
			this->closeHandler_ = *handler;

		return;
	}

	// The slider widget reads its own callbacks.
	if (key == "onSliderChanged" || key == "onSliderReleased")
		return;

	GuiEventType type = GuiEventType::Click;
	if (!gamegui::JsonGui::toEventType(key, type)) {
		LOG_WARNING(CATEGORY_GUI, "JsonGui: event '{}' of widget '{}' is not supported.", key, name);
		return;
	}

	MyGUI::EditBox* editBox = nullptr;
	if (type == GuiEventType::TextEdit || type == GuiEventType::TextEnter) {
		editBox = widget->castType<MyGUI::EditBox>(false);
		if (!editBox) {
			LOG_WARNING(CATEGORY_GUI, "JsonGui: event '{}' of widget '{}' requires an EditBox.", key, name);
			return;
		}
	}

	JsonGuiInstance::WidgetEvents& widgetEvents = this->widgetEvents_[widget];
	widgetEvents.name = name;
	widgetEvents.handlers[static_cast<size_t>(type)] = *handler;

	if (type == GuiEventType::Click && clickData)
		widgetEvents.clickData = *clickData;

	// The delegates stay once they are bound; a callback that is gone from the layout is an empty handler.
	if (dom.isBound[static_cast<size_t>(type)])
		return;

	dom.isBound[static_cast<size_t>(type)] = true;

	switch (type) {
	case GuiEventType::Click:
		widget->eventMouseButtonClick += MyGUI::newDelegate(this, &JsonGuiInstance::onMouseClick);
		break;
	case GuiEventType::Pressed:
		widget->eventMouseButtonPressed += MyGUI::newDelegate(this, &JsonGuiInstance::onMousePressed);
		break;
	case GuiEventType::Released:
		widget->eventMouseButtonReleased += MyGUI::newDelegate(this, &JsonGuiInstance::onMouseReleased);
		break;
	case GuiEventType::Drag:
		widget->eventMouseDrag += MyGUI::newDelegate(this, &JsonGuiInstance::onMouseDrag);
		break;
	case GuiEventType::MouseWheel:
		widget->eventMouseWheel += MyGUI::newDelegate(this, &JsonGuiInstance::onMouseWheel);
		break;
	case GuiEventType::TextEdit:
		editBox->eventEditTextChange += MyGUI::newDelegate(this, &JsonGuiInstance::onEditTextChange);
		break;
	case GuiEventType::TextEnter:
		editBox->eventEditSelectAccept += MyGUI::newDelegate(this, &JsonGuiInstance::onEditSelectAccept);
		break;
	default:
		break;
	}
}

void gamegui::JsonGuiInstance::queueEvent(MyGUI::Widget* sender, GuiEventType type, int x, int y, std::string text) {
	if (!this->eventSink_)
		return;

	const auto iterator = this->widgetEvents_.find(sender);
	if (iterator == this->widgetEvents_.end())
		return;

	const std::string& handler = iterator->second.handlers[static_cast<size_t>(type)];
	if (handler.empty())
		return;

	GuiEvent event;
	event.type = type;
	event.handler = handler;
	event.widget = iterator->second.name;
	event.text = std::move(text);
	event.data = iterator->second.clickData;
	event.x = x;
	event.y = y;

	this->context_.events.push(this->eventSink_, std::move(event));
}

void gamegui::JsonGuiInstance::onSoundClick(MyGUI::Widget* sender) {
	const auto found = this->widgetEvents_.find(sender);
	if (found != this->widgetEvents_.end() && !found->second.clickEffect.empty())
		this->context_.effects.playSound(found->second.clickEffect);
}

void gamegui::JsonGuiInstance::onSoundFocus(MyGUI::Widget* sender, MyGUI::Widget*) {
	const auto found = this->widgetEvents_.find(sender);
	if (found != this->widgetEvents_.end() && !found->second.focusEffect.empty())
		this->context_.effects.playSound(found->second.focusEffect);
}

void gamegui::JsonGuiInstance::onMouseClick(MyGUI::Widget* sender) {
	this->queueEvent(sender, GuiEventType::Click);
}

void gamegui::JsonGuiInstance::onMousePressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	if (id == MyGUI::MouseButton::Left)
		this->queueEvent(sender, GuiEventType::Pressed, this->toViewUnits(left), this->toViewUnits(top));
}

void gamegui::JsonGuiInstance::onMouseReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	if (id == MyGUI::MouseButton::Left)
		this->queueEvent(sender, GuiEventType::Released, this->toViewUnits(left), this->toViewUnits(top));
}

void gamegui::JsonGuiInstance::onMouseDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	if (id == MyGUI::MouseButton::Left)
		this->queueEvent(sender, GuiEventType::Drag, this->toViewUnits(left), this->toViewUnits(top));
}

void gamegui::JsonGuiInstance::onMouseWheel(MyGUI::Widget* sender, int rel) {
	this->queueEvent(sender, GuiEventType::MouseWheel, rel);
}

void gamegui::JsonGuiInstance::onScrollForward(MyGUI::Widget* sender, int rel) {
	// A widget that handles the wheel itself keeps it.
	const auto own = this->widgetEvents_.find(sender);
	if (own != this->widgetEvents_.end() && !own->second.handlers[static_cast<size_t>(GuiEventType::MouseWheel)].empty())
		return;

	const auto owner = this->scrollOwners_.find(sender);
	if (owner != this->scrollOwners_.end())
		this->queueEvent(owner->second, GuiEventType::MouseWheel, rel);
}

void gamegui::JsonGuiInstance::onEditTextChange(MyGUI::EditBox* sender) {
	this->queueEvent(sender, GuiEventType::TextEdit, 0, 0, sender->getOnlyText().asUTF8());
}

void gamegui::JsonGuiInstance::onEditSelectAccept(MyGUI::EditBox* sender) {
	this->queueEvent(sender, GuiEventType::TextEnter, 0, 0, sender->getOnlyText().asUTF8());
}
