#include "BlurrySubSkinRegistry.hpp"

#include "BlurrySubSkin.hpp"

#include <MyGui/MyGUI_CommonStateInfo.h>
#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_FactoryManager.h>
#include <MyGui/MyGUI_IObject.h>

void gamegui::BlurrySubSkinRegistry::createSubSkin(MyGUI::IObject*& object) {
	object = new BlurrySubSkin(*this);
}

void gamegui::BlurrySubSkinRegistry::registerFactories() {
	MyGUI::FactoryManager& factoryManager = MyGUI::FactoryManager::getInstance();

	factoryManager.registerFactory("BasisSkin", "BlurrySubSkin", MyGUI::newDelegate(this, &BlurrySubSkinRegistry::createSubSkin));
	factoryManager.registerFactory<MyGUI::SubSkinStateInfo>("BasisSkin/State", "BlurrySubSkin");
}

void gamegui::BlurrySubSkinRegistry::unregisterFactories() {
	if (!MyGUI::FactoryManager::getInstancePtr())
		return;

	MyGUI::FactoryManager& factoryManager = MyGUI::FactoryManager::getInstance();
	factoryManager.unregisterFactory("BasisSkin", "BlurrySubSkin");
	factoryManager.unregisterFactory("BasisSkin/State", "BlurrySubSkin");
}
