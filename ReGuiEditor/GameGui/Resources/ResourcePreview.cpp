#include "ResourcePreview.hpp"

#include "../Backend/MyGuiRenderManager.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Render/ResourceManager.hpp>
#include <Render/Resources/Texture2D.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Button.h>
#include <MyGui/MyGUI_Colour.h>
#include <MyGui/MyGUI_Exception.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_ILayer.h>
#include <MyGui/MyGUI_LayerManager.h>
#include <MyGui/MyGUI_EditBox.h>
#include <MyGui/MyGUI_Widget.h>

#include <algorithm>

gamegui::ResourcePreview::ResourcePreview(MyGuiRenderManager& renderManager, rend::Renderer& renderer) : renderManager_(renderManager), renderer_(renderer) {
	// Added here and not loaded from a layers file: loading one replaces the game's layers.
	MyGUI::LayerManager& layers = MyGUI::LayerManager::getInstance();
	if (!layers.isExist(LAYER))
		(void)layers.createLayerAt(LAYER, "OverlappedLayer", layers.getLayerCount());
}

bool gamegui::ResourcePreview::ensureTarget(uint32_t width, uint32_t height) {
	if (this->target_ && width <= this->targetWidth_ && height <= this->targetHeight_)
		return true;

	// Only grows: the pictures are of about the same size.
	width = std::max(width, this->targetWidth_);
	height = std::max(height, this->targetHeight_);

	rend::ResourceManager& resourceManager = this->renderer_.getResourceManager();
	rend::Texture2DHandle texture = resourceManager.createTexture2D(width, height, rend::Format::RGBA8_UNORM, rend::Texture2DFlags::ShaderResource | rend::Texture2DFlags::RenderTarget);
	if (!texture)
		return false;

	texture->setDebugName("ResourcePreview::Target (Texture)");

	rend::RenderViewHandle view = resourceManager.createRenderView(texture);
	if (!view)
		return false;

	view->setDebugName("ResourcePreview::Target (RenderView)");

	this->target_ = std::move(view);
	this->targetWidth_ = width;
	this->targetHeight_ = height;
	return true;
}

bool gamegui::ResourcePreview::draw(MyGUI::Widget* widget, int width, int height, PreviewImage& output) {
	if (!this->ensureTarget(static_cast<uint32_t>(width), static_cast<uint32_t>(height))) {
		output.error = "The picture could not be made.";
		return false;
	}

	MyGUI::ILayer* layer = MyGUI::LayerManager::getInstance().getByName(LAYER, false);
	if (!layer) {
		output.error = "There is no layer to draw the picture on.";
		return false;
	}

	this->renderer_.getD3D11Device().getDeviceContext1()->ClearRenderTargetView(this->target_->getRenderTargetView(), BACKGROUND);

	// The widget is only there for this one picture: the canvas never draws it.
	widget->setVisible(true);
	this->renderManager_.renderLayer(this->target_, layer);

	rend::Texture2DHandle texture = this->target_->getTexture();
	rend::Texture2DHandle staging = this->renderer_.getResourceManager().createTexture2D(texture->getWidth(), texture->getHeight(), texture->getFormat(), rend::Texture2DFlags::StagingRead);
	if (!staging || !texture->copyResource(staging.get())) {
		output.error = "The picture could not be read back.";
		return false;
	}

	std::vector<uint8_t> whole(staging->getTotalSize());
	if (!staging->readData(whole.data(), static_cast<uint32_t>(whole.size()))) {
		output.error = "The picture could not be read back.";
		return false;
	}

	// The target is bigger than the picture when an earlier one was.
	output.width = static_cast<uint32_t>(width);
	output.height = static_cast<uint32_t>(height);
	output.pixels.resize(static_cast<size_t>(width) * height * 4);
	const size_t sourceStride = static_cast<size_t>(texture->getWidth()) * 4;
	for (int row = 0; row < height; ++row)
		std::copy_n(whole.data() + row * sourceStride, static_cast<size_t>(width) * 4, output.pixels.data() + static_cast<size_t>(row) * width * 4);

	return true;
}

gamegui::PreviewImage gamegui::ResourcePreview::renderSkin(const std::string& skin, const std::string& widgetType, int width, int height, SkinState state) {
	PreviewImage output;
	width = std::clamp(width, 1, MAX_SIZE);
	height = std::clamp(height, 1, MAX_SIZE);

	MyGUI::Widget* widget = nullptr;
	try {
		widget = MyGUI::Gui::getInstance().createWidgetT(widgetType.empty() ? "Widget" : widgetType, skin, MyGUI::IntCoord(0, 0, width, height), MyGUI::Align::Default, LAYER);
	} catch (const MyGUI::Exception& exception) {
		output.error = exception.getDescription();
		return output;
	}

	if (state == SkinState::Disabled)
		widget->setEnabled(false);

	if (MyGUI::Button* button = widget->castType<MyGUI::Button>(false)) {
		if (state == SkinState::Highlighted)
			button->_setMouseFocus(true);
		else if (state == SkinState::Selected)
			button->setStateSelected(true);
	}

	(void)this->draw(widget, width, height, output);
	MyGUI::Gui::getInstance().destroyWidget(widget);
	return output;
}

gamegui::PreviewImage gamegui::ResourcePreview::renderText(const std::string& font, const std::string& text, int width, int height) {
	PreviewImage output;
	width = std::clamp(width, 1, MAX_SIZE);
	height = std::clamp(height, 1, MAX_SIZE);

	MyGUI::Widget* widget = nullptr;
	try {
		// An edit box that is not edited wraps its text, which a text box does not.
		widget = MyGUI::Gui::getInstance().createWidgetT("EditBox", "EditBoxEmpty", MyGUI::IntCoord(0, 0, width, height), MyGUI::Align::Default, LAYER);
		widget->setProperty("MultiLine", "true");
		widget->setProperty("WordWrap", "true");
		widget->setProperty("ReadOnly", "true");

		MyGUI::EditBox* box = widget->castType<MyGUI::EditBox>();
		box->setFontName(font);
		box->setTextColour(MyGUI::Colour::White);
		box->setCaption(text);
	} catch (const MyGUI::Exception& exception) {
		if (widget)
			MyGUI::Gui::getInstance().destroyWidget(widget);

		output.error = exception.getDescription();
		return output;
	}

	(void)this->draw(widget, width, height, output);
	MyGUI::Gui::getInstance().destroyWidget(widget);
	return output;
}
