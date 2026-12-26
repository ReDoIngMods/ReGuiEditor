#pragma once
#include <Render/Renderer.hpp>
#include <Render/Resources/RenderView.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace MyGUI {
	class Widget;
}

namespace gamegui {
	class MyGuiRenderManager;

	struct PreviewImage {
		std::vector<uint8_t> pixels; // RGBA, row after row from the top.
		uint32_t width = 0;
		uint32_t height = 0;
		std::string error;           // Why there is no picture.
	};

	// How a widget looks when the mouse is over it, when it is pressed down, or when it is turned off. Only a button has the first two.
	enum class SkinState {
		Normal,
		Highlighted,
		Selected,
		Disabled
	};

	// Draws a skin or a text in a font the way the game would, into a picture of its own: the canvas of the editor is not touched.
	class ResourcePreview {
		static constexpr const char* LAYER = "RgePreview";
		static constexpr int MAX_SIZE = 1024;
		static constexpr float BACKGROUND[4] = { 0.22f, 0.22f, 0.24f, 1.0f };

		MyGuiRenderManager& renderManager_;
		rend::Renderer& renderer_;

		rend::RenderViewHandle target_;
		uint32_t targetWidth_ = 0;
		uint32_t targetHeight_ = 0;

		[[nodiscard]] bool ensureTarget(uint32_t width, uint32_t height);
		[[nodiscard]] bool draw(MyGUI::Widget* widget, int width, int height, PreviewImage& output);
	public:
		ResourcePreview(MyGuiRenderManager& renderManager, rend::Renderer& renderer);

		// A widget of `widgetType` with the skin, `width` x `height` pixels big.
		[[nodiscard]] PreviewImage renderSkin(const std::string& skin, const std::string& widgetType, int width, int height, SkinState state = SkinState::Normal);

		// `text` in the font, in a box of the given size.
		[[nodiscard]] PreviewImage renderText(const std::string& font, const std::string& text, int width, int height);
	};
}
