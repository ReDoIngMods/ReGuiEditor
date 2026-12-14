#include "PreviewBoxBehavior.hpp"

#include "../JsonGuiInstance.hpp"
#include "../JsonGuiParsing.hpp"

#include <GameGui/Backend/MyGuiTexture.hpp>
#include <GameGui/Preview/BlueprintScene.hpp>
#include <GameGui/Preview/PreviewRenderer.hpp>
#include <GameGui/Widgets/ItemIcons.hpp>

#include <Base/Json/JSONHash.hpp>
#include <Base/Uuid/Uuid.hpp>
#include <Platform/FileSystem/FileSystem.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_ImageBox.h>
#include <MyGui/MyGUI_RenderManager.h>
#include <MyGui/MyGUI_TextBox.h>
#include <MyGui/MyGUI_Types.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

constexpr auto CONSUMED_KEYS = std::to_array<std::string_view>({ "ItemPreview", "BlueprintPreviewPath", "BlueprintPreview" });
constexpr auto THUMBNAILS = std::to_array<const char*>({ "icon.png", "preview.png", "thumbnail.png" });

// The icon of the warning, in view units.
constexpr float WARNING_ICON_SIZE = 48.0f;
constexpr float WARNING_TEXT_HEIGHT = 40.0f;

bool gamegui::PreviewBoxBehavior::consumes(std::string_view key) const {
	return std::find(CONSUMED_KEYS.begin(), CONSUMED_KEYS.end(), key) != CONSUMED_KEYS.end();
}

void gamegui::PreviewBoxBehavior::createParts() {
	this->image_ = this->widget_->createWidgetT("ImageBox", "ImageBox", MyGUI::IntCoord(0, 0, 10, 10), MyGUI::Align::Default);
	this->image_->setNeedMouseFocus(false);

	this->warning_ = this->widget_->createWidgetT("Widget", "PanelEmpty", MyGUI::IntCoord(0, 0, 10, 10), MyGUI::Align::Default);
	this->warning_->setNeedMouseFocus(false);

	this->warningIcon_ = this->warning_->createWidgetT("ImageBox", "ImageBox", MyGUI::IntCoord(0, 0, 10, 10), MyGUI::Align::Default);
	this->warningIcon_->setNeedMouseFocus(false);
	this->warningIcon_->castType<MyGUI::ImageBox>()->setImageTexture(WARNING_ICON);

	this->warningText_ = this->warning_->createWidgetT("TextBox", "TextBox", MyGUI::IntCoord(0, 0, 10, 10), MyGUI::Align::Default);
	this->warningText_->setNeedMouseFocus(false);
	this->warningText_->setProperty("TextAlign", "Center");
	this->warningText_->setProperty("TextColour", "1 1 1 1");
	this->warningText_->setProperty("Caption", WARNING_TEXT);

	this->image_->setVisible(false);
	this->warning_->setVisible(false);
}

void gamegui::PreviewBoxBehavior::layout() {
	const MyGUI::IntSize size = this->widget_->getSize();

	this->image_->setCoord(0, 0, size.width, size.height);
	this->warning_->setCoord(0, 0, size.width, size.height);

	const int iconSize = std::min(this->gui_.toPixels(WARNING_ICON_SIZE), std::min(size.width, size.height));
	const int textHeight = this->gui_.toPixels(WARNING_TEXT_HEIGHT);
	const int top = std::max((size.height - iconSize - textHeight) / 2, 0);

	this->warningIcon_->setCoord((size.width - iconSize) / 2, top, iconSize, iconSize);
	this->warningText_->setCoord(0, top + iconSize, size.width, textHeight);
}

void gamegui::PreviewBoxBehavior::showImage(const std::string& texture) {
	this->image_->castType<MyGUI::ImageBox>()->setImageTexture(texture);
	this->image_->setVisible(true);
	this->warning_->setVisible(false);
}

void gamegui::PreviewBoxBehavior::showItemIcon(const std::string& uuid) {
	const std::optional<base::Uuid> parsed = base::Uuid::fromString(uuid);
	if (parsed && gamegui::ItemIcons::find(*parsed)) {
		gamegui::ItemIcons::show(this->image_->castType<MyGUI::ImageBox>(), *parsed);
		this->image_->setVisible(true);
		this->warning_->setVisible(false);
		return;
	}

	// An item without an icon is drawn as the box that it is, if it is a shape.
	if (!this->showScene(gamegui::makeShapeScene(parsed ? parsed->toString() : uuid, this->gui_.getShapes())))
		this->showWarning();
}

void gamegui::PreviewBoxBehavior::destroyTexture() {
	if (!this->texture_)
		return;

	if (this->image_)
		this->image_->castType<MyGUI::ImageBox>()->setImageTexture("");

	MyGUI::RenderManager::getInstance().destroyTexture(this->texture_);
	this->texture_ = nullptr;
}

gamegui::PreviewBoxBehavior::~PreviewBoxBehavior() {
	this->destroyTexture();
}

// Draws the scene on a picture of the size of the widget, which is as large as the widget is at most 256 across.
bool gamegui::PreviewBoxBehavior::showScene(const std::vector<SceneBox>& boxes) {
	if (boxes.empty())
		return false;

	constexpr int MAX_SIZE = 256;
	const MyGUI::IntSize box = this->widget_->getSize();
	const int longest = std::max(std::max(box.width, box.height), 1);
	const float shrink = longest > MAX_SIZE ? static_cast<float>(MAX_SIZE) / static_cast<float>(longest) : 1.0f;
	const MyGUI::IntSize size(std::max(static_cast<int>(static_cast<float>(box.width) * shrink), 8), std::max(static_cast<int>(static_cast<float>(box.height) * shrink), 8));

	if (!this->texture_ || this->textureSize_ != size) {
		this->destroyTexture();

		static uint32_t nextTexture = 0;
		this->textureName_ = "ReGuiPreview" + std::to_string(nextTexture++);

		MyGUI::RenderManager& renderManager = MyGUI::RenderManager::getInstance();
		this->texture_ = renderManager.createTexture(this->textureName_);
		if (!this->texture_)
			return false;

		this->texture_->createManual(size.width, size.height, MyGUI::TextureUsage::RenderTarget, MyGUI::PixelFormat::R8G8B8A8);
		this->textureSize_ = size;
	}

	rend::Texture2DHandle target = static_cast<gamegui::MyGuiTexture*>(this->texture_)->getTexture();
	if (!target || !this->gui_.getPreviews().render(boxes, target))
		return false;

	this->image_->castType<MyGUI::ImageBox>()->setImageTexture(this->textureName_);
	this->image_->setVisible(true);
	this->warning_->setVisible(false);
	return true;
}

void gamegui::PreviewBoxBehavior::showWarning() {
	this->image_->setVisible(false);
	this->warning_->setVisible(true);
}

std::string gamegui::PreviewBoxBehavior::findThumbnail(const std::string& path) const {
	platform::FileSystem& fileSystem = this->gui_.getFileSystem();

	// The path leads to the blueprint file or to the folder it is in.
	std::filesystem::path folder = path;
	if (folder.has_extension())
		folder = folder.parent_path();

	for (const char* name : THUMBNAILS) {
		const std::string candidate = (folder / name).generic_string();
		if (fileSystem.exists(candidate))
			return candidate;
	}

	return {};
}

void gamegui::PreviewBoxBehavior::apply(PreviewKind kind, const std::string& value, const base::JSONValue& blueprint, bool force) {
	std::string key;
	switch (kind) {
	case PreviewKind::Item:
		key = "item:" + value;
		break;
	case PreviewKind::Path:
		key = "path:" + value;
		break;
	case PreviewKind::Blueprint:
		key = "inline:" + std::to_string(std::hash<base::JSONValue>()(blueprint));
		break;
	case PreviewKind::Clear:
		break;
	}

	if (!force && key == this->shownKey_)
		return;

	this->shownKey_ = key;

	switch (kind) {
	case PreviewKind::Item:
		this->showItemIcon(value);
		break;
	case PreviewKind::Path: {
		// The path leads to the blueprint file or to the folder it is in.
		const std::filesystem::path path = value;
		const std::string file = path.has_extension() ? value : (path / "blueprint.json").generic_string();

		base::JSONValue document;
		if (this->gui_.getFileSystem().readJsonFile(file, document) && this->showScene(gamegui::makeBlueprintScene(document, this->gui_.getShapes())))
			break;

		const std::string thumbnail = this->findThumbnail(value);
		if (thumbnail.empty())
			this->showWarning();
		else
			this->showImage(thumbnail);

		break;
	}
	case PreviewKind::Blueprint:
		if (!this->showScene(gamegui::makeBlueprintScene(blueprint, this->gui_.getShapes())))
			this->showWarning();

		break;
	case PreviewKind::Clear:
		this->image_->setVisible(false);
		this->warning_->setVisible(false);
		break;
	}
}

void gamegui::PreviewBoxBehavior::setPreview(PreviewKind kind, std::string value, base::JSONValue blueprint) {
	if (!this->image_)
		this->createParts();

	this->hasOverride_ = true;
	this->overrideKind_ = kind;
	this->overrideValue_ = std::move(value);
	this->overrideBlueprint_ = std::move(blueprint);
	this->layout();
	this->apply(this->overrideKind_, this->overrideValue_, this->overrideBlueprint_, false);
}

void gamegui::PreviewBoxBehavior::update(const base::JSONValue& node, bool force) {
	if (!this->image_)
		this->createParts();

	this->layout();

	// A node that was applied again whole takes the preview back from the script.
	if (force)
		this->hasOverride_ = false;

	if (this->hasOverride_) {
		this->apply(this->overrideKind_, this->overrideValue_, this->overrideBlueprint_, false);
		return;
	}

	const std::string item = gamegui::JsonGui::getString(node, "ItemPreview");
	const std::string blueprintPath = gamegui::JsonGui::getString(node, "BlueprintPreviewPath");
	const base::JSONValue& blueprint = gamegui::JsonGui::getValue(node, "BlueprintPreview");

	if (!item.empty() && item != "00000000-0000-0000-0000-000000000000")
		this->apply(PreviewKind::Item, item, {}, force);
	else if (!blueprintPath.empty())
		this->apply(PreviewKind::Path, blueprintPath, {}, force);
	else if (!gamegui::JsonGui::isEmptyDocument(blueprint))
		this->apply(PreviewKind::Blueprint, {}, blueprint, force);
	else
		this->apply(PreviewKind::Clear, {}, {}, force);
}
