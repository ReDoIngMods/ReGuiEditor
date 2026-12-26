#include "FontManager.hpp"

#include "FreeTypeFont.hpp"

#include "../Backend/MyGuiRenderManager.hpp"
#include "../Content/ResolutionManager.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <MyGui/MyGUI_Delegate.h>
#include <MyGui/MyGUI_FactoryManager.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_IObject.h>
#include <MyGui/MyGUI_IResource.h>
#include <MyGui/MyGUI_ResourceManager.h>
#include <MyGui/MyGUI_TextBox.h>
#include <MyGui/MyGUI_Widget.h>

#include <freetype/freetype.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

void gamegui::FontManager::createFreeTypeFont(MyGUI::IObject*& object) {
	object = new FreeTypeFont(*this);
}

void gamegui::FontManager::clearFonts() {
	std::vector<MyGUI::IResourcePtr> resources = std::move(this->loadedResources_);
	this->loadedResources_.clear();

	MyGUI::ResourceManager& resourceManager = MyGUI::ResourceManager::getInstance();
	for (MyGUI::ResourceManager::EnumeratorPtr enumerator = resourceManager.getEnumerator(); enumerator.next();) {
		if (enumerator.current().second->getClassTypeName() == "FreeTypeFont" && std::ranges::find(resources, enumerator.current().second) == resources.end())
			resources.push_back(enumerator.current().second);
	}

	for (const MyGUI::IResourcePtr& resource : resources)
		resourceManager.removeResource(resource);
}

bool gamegui::FontManager::initialize() {
	if (FT_Init_FreeType(&this->ftLibrary_) != 0) {
		LOG_ERROR(CATEGORY_GUI, "Failed to initialize the FreeType library.");
		return false;
	}

	MyGUI::FactoryManager& factoryManager = MyGUI::FactoryManager::getInstance();
	factoryManager.registerFactory(FACTORY_CATEGORY, FACTORY_TYPE, MyGUI::newDelegate(this, &FontManager::createFreeTypeFont));

	(void)this->charsetRules_.load(FONT_CHARSET_RULES_PATH, this->fileSystem_);

	this->renderManager_.registerShader("FontShader", "$RGE_DATA/Shaders/gui_mygui_font.hlsl", "$RGE_DATA/Shaders/gui_mygui_font.hlsl");
	return true;
}

void gamegui::FontManager::cleanup() {
	this->clearFonts();

	MyGUI::FactoryManager& factoryManager = MyGUI::FactoryManager::getInstance();
	factoryManager.unregisterFactory(FACTORY_CATEGORY, FACTORY_TYPE);

	if (this->ftLibrary_) {
		FT_Done_FreeType(this->ftLibrary_);
		this->ftLibrary_ = nullptr;
	}
}

bool gamegui::FontManager::loadOneXml(const std::string& xmlFilePath) {
	MyGUI::ResourceManager& resourceManager = MyGUI::ResourceManager::getInstance();

	std::unordered_set<std::string> existingNames;
	for (MyGUI::ResourceManager::EnumeratorPtr enumerator = resourceManager.getEnumerator(); enumerator.next();)
		existingNames.insert(enumerator.current().first);

	if (!resourceManager.load(xmlFilePath)) {
		LOG_ERROR(CATEGORY_GUI, "Failed to load the MyGUI font XML file: {}", xmlFilePath);
		return false;
	}

	for (MyGUI::ResourceManager::EnumeratorPtr enumerator = resourceManager.getEnumerator(); enumerator.next();) {
		if (!existingNames.contains(enumerator.current().first))
			this->loadedResources_.push_back(enumerator.current().second);
	}

	return true;
}

bool gamegui::FontManager::loadFontXml(const std::string& xmlFilePath) {
	if (this->lastFontXmlPath_ == xmlFilePath)
		return true;

	this->clearFonts();
	this->lastFontXmlPath_ = xmlFilePath;

	if (!this->loadOneXml(xmlFilePath))
		return false;

	for (const std::string& extra : this->extraFontXmls_)
		(void)this->loadOneXml(extra);

	return true;
}

bool gamegui::FontManager::addFontXml(const std::string& xmlFilePath) {
	if (std::ranges::find(this->extraFontXmls_, xmlFilePath) != this->extraFontXmls_.end())
		return true;

	this->extraFontXmls_.push_back(xmlFilePath);
	return this->reloadFonts();
}

void gamegui::FontManager::removeFontXml(const std::string& xmlFilePath) {
	const auto found = std::ranges::find(this->extraFontXmls_, xmlFilePath);
	if (found == this->extraFontXmls_.end())
		return;

	this->extraFontXmls_.erase(found);
	(void)this->reloadFonts();
}

float gamegui::FontManager::getScaleFactor() const {
	return std::pow(static_cast<float>(this->resolutionManager_.getResolutionWidth()) / REFERENCE_RESOLUTION_WIDTH, SCALE_EXPONENT);
}

void gamegui::FontManager::publishStatus(const std::string& text) const {
	if (this->status_)
		this->status_(text);
}

void gamegui::FontManager::refreshText(MyGUI::Widget* widget) {
	if (MyGUI::TextBox* textBox = widget->castType<MyGUI::TextBox>(false))
		textBox->setFontName(textBox->getFontName());

	for (MyGUI::EnumeratorWidgetPtr children = widget->getEnumerator(); children.next();)
		refreshText(children.current());
}

void gamegui::FontManager::flushPendingGlyphs() {
	bool rebuilt = false;

	MyGUI::ResourceManager& resourceManager = MyGUI::ResourceManager::getInstance();
	for (MyGUI::ResourceManager::EnumeratorPtr enumerator = resourceManager.getEnumerator(); enumerator.next();) {
		if (FreeTypeFont* font = enumerator.current().second->castType<FreeTypeFont>(false))
			rebuilt = font->flushPendingGlyphs() || rebuilt;
	}

	if (!rebuilt)
		return;

	for (MyGUI::EnumeratorWidgetPtr roots = MyGUI::Gui::getInstance().getEnumerator(); roots.next();)
		refreshText(roots.current());
}

bool gamegui::FontManager::reloadFonts() {
	if (this->lastFontXmlPath_.empty())
		return true;

	const std::string path = this->lastFontXmlPath_;
	this->lastFontXmlPath_.clear();
	if (!this->loadFontXml(path))
		return false;

	for (MyGUI::EnumeratorWidgetPtr roots = MyGUI::Gui::getInstance().getEnumerator(); roots.next();)
		refreshText(roots.current());

	return true;
}
