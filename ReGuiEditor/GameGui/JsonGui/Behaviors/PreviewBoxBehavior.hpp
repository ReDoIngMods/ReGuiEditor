#pragma once
#include "../JsonGuiTypes.hpp"
#include "../NodeBehavior.hpp"

#include <GameGui/Preview/PreviewScene.hpp>

#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <string>
#include <string_view>
#include <vector>

namespace gamegui {
	// `PreviewBox`: shows an item or a blueprint in 3D. The editor draws a blueprint as the boxes of its blocks and parts (see BoxRenderer), seen from a corner.
	// An item shows its icon, or its box if it has no icon. Where nothing can be drawn it shows the thumbnail that lies next to the blueprint, and then a warning.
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

		// The picture that the boxes were drawn on.
		MyGUI::ITexture* texture_ = nullptr;
		std::string textureName_;
		MyGUI::IntSize textureSize_;

		// The blueprint of the last `Blueprint` that was applied.
		base::JSONValue blueprint_;

		// What `setPreview` set, which takes the place of the keys of the node until the node is applied again.
		bool hasOverride_ = false;
		PreviewKind overrideKind_ = PreviewKind::Clear;
		std::string overrideValue_;
		base::JSONValue overrideBlueprint_;

		void apply(PreviewKind kind, const std::string& value, const base::JSONValue& blueprint, bool force);
		bool showScene(const std::vector<SceneBox>& boxes);
		void destroyTexture();

		void createParts();
		void layout();
		void showImage(const std::string& texture);
		void showItemIcon(const std::string& uuid);
		void showWarning();

		// The thumbnail next to the blueprint, empty if there is none.
		[[nodiscard]] std::string findThumbnail(const std::string& path) const;
	public:
		PreviewBoxBehavior(JsonGuiInstance& gui, MyGUI::Widget* widget) : gui_(gui), widget_(widget) {}
		~PreviewBoxBehavior() override;

		PreviewBoxBehavior(const PreviewBoxBehavior&) = delete;
		PreviewBoxBehavior& operator=(const PreviewBoxBehavior&) = delete;
		PreviewBoxBehavior(PreviewBoxBehavior&&) = delete;
		PreviewBoxBehavior& operator=(PreviewBoxBehavior&&) = delete;

		void setPreview(PreviewKind kind, std::string value, base::JSONValue blueprint = {});

		void update(const base::JSONValue& node, bool force) override;
		[[nodiscard]] bool consumes(std::string_view key) const override;
	};
}
