#include "ItemIcons.hpp"

#include <Base/Uuid/Uuid.hpp>

#include <MyGui/MyGUI_ImageBox.h>
#include <MyGui/MyGUI_ResourceImageSet.h>
#include <MyGui/MyGUI_ResourceManager.h>

std::optional<gamegui::ItemIcons::Icon> gamegui::ItemIcons::find(const base::Uuid& uuid) {
	const std::string name = uuid.toString();

	for (const char* setName : SETS) {
		MyGUI::IResource* resource = MyGUI::ResourceManager::getInstance().getByName(setName, false);
		const MyGUI::ResourceImageSet* set = resource ? resource->castType<MyGUI::ResourceImageSet>(false) : nullptr;
		if (set && !set->getIndexInfo(GROUP, name).texture.empty())
			return Icon{ setName, GROUP, name };
	}

	return std::nullopt;
}

void gamegui::ItemIcons::show(MyGUI::ImageBox* image, const base::Uuid& uuid) {
	const std::optional<Icon> icon = find(uuid);
	if (!icon) {
		image->setVisible(false);
		return;
	}

	image->setVisible(true);
	image->setItemResource(icon->resource);
	image->setItemGroup(icon->group);
	image->setItemName(icon->name);
}
