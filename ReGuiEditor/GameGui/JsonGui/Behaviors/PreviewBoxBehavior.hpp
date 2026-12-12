#pragma once
#include "../JsonGuiTypes.hpp"
#include "../NodeBehavior.hpp"

#include <MyGui/MyGUI_Widget.h>

#include <string>
#include <string_view>

namespace gamegui {
	// `PreviewBox`: the game shows an item or a blueprint in 3D here. The editor has no way of that, so it shows the picture that stands for it:
	// the icon of an `ItemPreview`, or the thumbnail that lies next to the file of a `BlueprintPreviewPath`. Where there is none, and for an inline `BlueprintPreview`, it shows a warning.
	class PreviewBoxBehavior final : public NodeBehavior {
		static constexpr const char* WARNING_ICON = "gui_icon_popup_alert.png";
		static constexpr const char* WARNING_TEXT = "Cannot preview here";

		JsonGuiInstance& gui_;
		MyGUI::Widget* widget_;

		MyGUI::Widget* image_ = nullptr;
		MyGUI::Widget* warning_ = nullptr;
		MyGUI::Widget* warningIcon_ = nullptr;
		MyGUI::Widget* warningText_ = nullptr;

		std::string shownKey_;

		// What `setPreview` set, which takes the place of the keys of the node until the node is applied again.
		bool hasOverride_ = false;
		PreviewKind overrideKind_ = PreviewKind::Clear;
		std::string overrideValue_;

		void apply(PreviewKind kind, const std::string& value, bool force);

		void createParts();
		void layout();
		void showImage(const std::string& texture);
		void showItemIcon(const std::string& uuid);
		void showWarning();

		// The thumbnail next to the blueprint, empty if there is none.
		[[nodiscard]] std::string findThumbnail(const std::string& path) const;
	public:
		PreviewBoxBehavior(JsonGuiInstance& gui, MyGUI::Widget* widget) : gui_(gui), widget_(widget) {}

		void setPreview(PreviewKind kind, std::string value);

		void update(const base::JSONValue& node, bool force) override;
		[[nodiscard]] bool consumes(std::string_view key) const override;
	};
}
