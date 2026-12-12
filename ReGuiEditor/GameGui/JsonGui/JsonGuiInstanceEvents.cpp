#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include "JsonGuiInstance.hpp"

#include "JsonGuiParsing.hpp"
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


void gamegui::JsonGuiInstance::bindEvent(MyGUI::Widget* widget, const std::string& name, std::string_view key, const base::JSONValue& value, bool isRoot) {
	const std::string* handler = value.get<std::string>();
	if (!handler || handler->empty()) {
		LOG_WARNING(CATEGORY_GUI, "JsonGui: event '{}' of widget '{}' must be the name of a Lua function.", key.data(), name.c_str());
		return;
	}

	if (key == "onClose") {
		if (!isRoot) {
			LOG_WARNING(CATEGORY_GUI, "JsonGui: 'onClose' is only supported on the root widget (found on '{}').", name.c_str());
			return;
		}

		this->rootName_ = name;
		if (!this->closeCallbackCleared_)
			this->closeHandler_ = *handler;

		return;
	}

	GuiEventType type = GuiEventType::Click;
	if (!gamegui::JsonGui::toEventType(key, type)) {
		LOG_WARNING(CATEGORY_GUI, "JsonGui: event '{}' of widget '{}' is not supported.", key.data(), name.c_str());
		return;
	}

	MyGUI::EditBox* editBox = nullptr;
	if (type == GuiEventType::TextEdit || type == GuiEventType::TextEnter) {
		editBox = widget->castType<MyGUI::EditBox>(false);
		if (!editBox) {
			LOG_WARNING(CATEGORY_GUI, "JsonGui: event '{}' of widget '{}' requires an EditBox.", key.data(), name.c_str());
			return;
		}
	}

	JsonGuiInstance::WidgetEvents& widgetEvents = this->widgetEvents_[widget];
	widgetEvents.name = name;
	widgetEvents.handlers[static_cast<size_t>(type)] = *handler;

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
	event.x = x;
	event.y = y;

	this->context_.events.push(this->eventSink_, std::move(event));
}

void gamegui::JsonGuiInstance::onMouseClick(MyGUI::Widget* sender) {
	this->queueEvent(sender, GuiEventType::Click);
}

void gamegui::JsonGuiInstance::onMousePressed(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	if (id == MyGUI::MouseButton::Left)
		this->queueEvent(sender, GuiEventType::Pressed, left, top);
}

void gamegui::JsonGuiInstance::onMouseReleased(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	if (id == MyGUI::MouseButton::Left)
		this->queueEvent(sender, GuiEventType::Released, left, top);
}

void gamegui::JsonGuiInstance::onMouseDrag(MyGUI::Widget* sender, int left, int top, MyGUI::MouseButton id) {
	if (id == MyGUI::MouseButton::Left)
		this->queueEvent(sender, GuiEventType::Drag, left, top);
}

void gamegui::JsonGuiInstance::onMouseWheel(MyGUI::Widget* sender, int rel) {
	this->queueEvent(sender, GuiEventType::MouseWheel, rel);
}

void gamegui::JsonGuiInstance::onEditTextChange(MyGUI::EditBox* sender) {
	this->queueEvent(sender, GuiEventType::TextEdit, 0, 0, sender->getOnlyText().asUTF8());
}

void gamegui::JsonGuiInstance::onEditSelectAccept(MyGUI::EditBox* sender) {
	this->queueEvent(sender, GuiEventType::TextEnter, 0, 0, sender->getOnlyText().asUTF8());
}

void gamegui::JsonGuiInstance::closeByUser() {
	if (!this->active_)
		return;

	if (this->eventSink_ && !this->closeHandler_.empty()) {
		GuiEvent event;
		event.type = GuiEventType::Close;
		event.handler = this->closeHandler_;
		event.widget = this->rootName_;

		this->context_.events.push(this->eventSink_, std::move(event));
	}

	this->close();
}
