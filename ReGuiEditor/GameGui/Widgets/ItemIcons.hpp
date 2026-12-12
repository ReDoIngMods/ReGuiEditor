#pragma once
#include <array>
#include <optional>
#include <string>

namespace base {
	struct Uuid;
}

namespace MyGUI {
	class ImageBox;
}

namespace gamegui {
	// The icons of the items, which the game keeps in the image sets of its three content packs.
	class ItemIcons final {
		static constexpr auto SETS = std::to_array<const char*>({ "ItemIconsSetSurvival0", "ItemIconsSet0", "ItemIconsSetFuture0" });
		static constexpr const char* GROUP = "ItemIcons";
	public:
		struct Icon {
			std::string resource;
			std::string group;
			std::string name;
		};

		// Null if no pack has an icon for the item.
		[[nodiscard]] static std::optional<Icon> find(const base::Uuid& uuid);

		// Shows the icon of the item on the image box, which is hidden if there is none.
		static void show(MyGUI::ImageBox* image, const base::Uuid& uuid);
	};
}
