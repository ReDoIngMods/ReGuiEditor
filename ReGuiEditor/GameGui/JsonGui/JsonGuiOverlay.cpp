#include "JsonGuiOverlay.hpp" // VCIC-Excluded

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_RenderFormat.h>
#include <MyGui/MyGUI_RenderManager.h>

#include <string>


static const std::string OVERLAY_SHADER      = "Dashed";
static const std::string OVERLAY_TEXTURE     = "ReGuiDashedOverlay";
static const std::string OVERLAY_SHADER_FILE = "$RGE_DATA/Shaders/gui_dashed.hlsl";

void gamegui::JsonGui::registerOverlayShader() {
	MyGUI::RenderManager& renderManager = MyGUI::RenderManager::getInstance();
	renderManager.registerShader(OVERLAY_SHADER, OVERLAY_SHADER_FILE, OVERLAY_SHADER_FILE);

	MyGUI::ITexture* texture = renderManager.createTexture(OVERLAY_TEXTURE);
	if (!texture) {
		LOG_ERROR(CATEGORY_GUI, "JsonGui: failed to create the blank skin overlay texture.");
		return;
	}

	texture->createManual(1, 1, MyGUI::TextureUsage::Default, MyGUI::PixelFormat::R8G8B8A8);
	texture->setShader(OVERLAY_SHADER);
}
