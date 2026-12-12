#include "JsonGuiInstance.hpp"
#include "JsonGuiOverlay.hpp"

#include <MyGui/MyGUI_FactoryManager.h>
#include <MyGui/MyGUI_ScrollView.h>
#include <MyGui/MyGUI_Widget.h>


void gamegui::JsonGuiInstance::registerWidgetFactories() {
	MyGUI::FactoryManager& factories = MyGUI::FactoryManager::getInstance();
	factories.registerFactory<MyGUI::ScrollView>("Widget", "ScrollViewPanel");

	const char* types[] = {
		"SubLayout",        "EffectBox",  "PreviewBox",
		"JsonContainerBox", "EditorMenu", "HorizontalSliderBox",
		"HyperTextLine",    "HyperTextBox"
	};

	for (const char* type : types)
		factories.registerFactory<MyGUI::Widget>("Widget", type);
}

void gamegui::JsonGuiInstance::registerOverlayShader() {
	gamegui::JsonGui::registerOverlayShader();
}
