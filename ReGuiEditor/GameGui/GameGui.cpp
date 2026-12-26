#include "GameGui.hpp"

#include <MyGui/MyGUI_InputManager.h>
#include <MyGui/MyGUI_MouseButton.h>
#include <MyGui/MyGUI_KeyCode.h>

#include "Background/BackgroundImageHelper.hpp"
#include "Backend/MyGuiRenderManager.hpp"
#include "Blur/BlurManager.hpp"
#include "Blur/BlurrySubSkinRegistry.hpp"
#include "Blur/BlurrySubSkinRenderer.hpp"
#include "Content/DataManager.hpp"
#include "Content/LanguageManager.hpp"
#include "Content/ResolutionManager.hpp"
#include "Fonts/FontManager.hpp"
#include "JsonGui/JsonGuiInstance.hpp"
#include "JsonGui/JsonGuiTypes.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Platform/Audio/AudioEngine.hpp>
#include <Platform/FileSystem/FileSystem.hpp>

#include <Render/Common/Format.hpp>
#include <Render/ResourceManager.hpp>
#include <Render/Resources/Texture2D.hpp>

#include <FreeImage/FreeImage.h>

#include <MyGui/MyGUI_Exception.h>
#include <MyGui/MyGUI_FontManager.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_IFont.h>
#include <MyGui/MyGUI_LanguageManager.h>
#include <MyGui/MyGUI_LogManager.h>
#include <MyGui/MyGUI_LogSource.h>
#include <MyGui/MyGUI_ResourceManager.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

bool gamegui::GameGui::createRenderTarget(uint32_t width, uint32_t height) {
	this->renderView_.reset();

	rend::ResourceManager& resourceManager = this->deps_.renderer.getResourceManager();

	rend::Texture2DHandle texture = resourceManager.createTexture2D(width, height, rend::Format::RGBA8_UNORM, rend::Texture2DFlags::ShaderResource | rend::Texture2DFlags::RenderTarget);
	if (!texture) {
		LOG_ERROR(CATEGORY_GUI, "Failed to create the render target texture.");
		return false;
	}

	texture->setDebugName("GameGui::RenderTarget (Texture)");

	this->renderView_ = resourceManager.createRenderView(texture);
	if (!this->renderView_) {
		LOG_ERROR(CATEGORY_GUI, "Failed to create the render target view.");
		return false;
	}

	this->renderView_->setDebugName("GameGui::RenderTarget (RenderView)");

	this->renderTargetWidth_ = width;
	this->renderTargetHeight_ = height;

	this->renderManager_->setRenderView(this->renderView_);
	this->renderManager_->setViewSize(static_cast<int>(width), static_cast<int>(height));
	return true;
}

bool gamegui::GameGui::captureCanvas(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height) {
	if (!this->renderView_ || !this->renderView_->getTexture())
		return false;

	rend::Texture2DHandle canvas = this->renderView_->getTexture();
	rend::Texture2DHandle staging = this->deps_.renderer.getResourceManager().createTexture2D(canvas->getWidth(), canvas->getHeight(), canvas->getFormat(), rend::Texture2DFlags::StagingRead);
	if (!staging || !canvas->copyResource(staging.get()))
		return false;

	width = canvas->getWidth();
	height = canvas->getHeight();
	pixels.resize(staging->getTotalSize());
	return staging->readData(pixels.data(), static_cast<uint32_t>(pixels.size()));
}

bool gamegui::GameGui::initializeLogging() {
	this->logManager_ = std::make_unique<MyGUI::LogManager>();
	this->logManager_->setSTDOutputEnabled(false);

	this->logSource_ = std::make_unique<MyGUI::LogSource>();
	this->logSource_->addLogListener(&this->logListener_);
	this->logSource_->open();

	this->logManager_->addLogSource(this->logSource_.get());
	return true;
}

bool gamegui::GameGui::initializeRendering() {
	this->dataManager_ = std::make_unique<DataManager>(this->deps_.fileSystem);
	for (const char* directory : SEARCH_DIRECTORIES)
		this->dataManager_->addSearchDirectory(directory);

	for (const char* directory : RECURSIVE_SEARCH_DIRECTORIES)
		this->dataManager_->addSearchDirectory(directory, true);

	this->renderManager_ = std::make_unique<MyGuiRenderManager>(this->deps_.renderer, this->deps_.fileSystem, this->deps_.cache);
	try {
		if (!this->renderManager_->initialise()) {
			LOG_ERROR(CATEGORY_GUI, "Failed to initialize the MyGUI render manager.");
			return false;
		}
	} catch (const MyGUI::Exception& exception) {
		LOG_ERROR(CATEGORY_GUI, "Failed to initialize the MyGUI render manager: {}", exception.getFullDescription());
		return false;
	}

	return this->createRenderTarget(this->deps_.config.canvasWidth, this->deps_.config.canvasHeight);
}

bool gamegui::GameGui::initializeGui() {
	this->gui_ = std::make_unique<MyGUI::Gui>();
	try {
		this->gui_->initialise("");
	} catch (const MyGUI::Exception& exception) {
		LOG_ERROR(CATEGORY_GUI, "Failed to initialize MyGUI: {}", exception.getFullDescription());
		return false;
	}

	gamegui::JsonGuiInstance::registerWidgetFactories();
	gamegui::JsonGuiInstance::registerOverlayShader();
	return true;
}

bool gamegui::GameGui::initializeBlurring() {
	const platform::Configuration& config = this->deps_.config;

	rend::ResourceManager& resourceManager = this->deps_.renderer.getResourceManager();
	this->blurManager_ = std::make_unique<BlurManager>(resourceManager);
	if (!this->blurManager_->initialize(config.canvasWidth, config.canvasHeight)) {
		LOG_ERROR(CATEGORY_GUI, "Failed to initialize the blur manager.");
		return false;
	}

	this->blurRenderer_ = std::make_unique<BlurrySubSkinRenderer>(resourceManager);
	if (!this->blurRenderer_->initialize()) {
		LOG_ERROR(CATEGORY_GUI, "Failed to initialize the blurry sub skin renderer.");
		return false;
	}

	this->blurRegistry_ = std::make_unique<BlurrySubSkinRegistry>(*this->blurRenderer_, resourceManager);
	this->blurRegistry_->registerFactories();

	return true;
}

bool gamegui::GameGui::loadResourceFiles() {
	MyGUI::ResourceManager& resourceManager = MyGUI::ResourceManager::getInstance();
	for (const char* resourceFile : RESOURCE_FILES) {
		try {
			if (!resourceManager.load(resourceFile)) {
				LOG_ERROR(CATEGORY_GUI, "Failed to load the MyGUI resource file: {}", resourceFile);
				return false;
			}
		} catch (const MyGUI::Exception& exception) {
			LOG_ERROR(CATEGORY_GUI, "Failed to load the MyGUI resource file {}: {}", resourceFile, exception.getFullDescription());
			return false;
		}
	}

	return true;
}

bool gamegui::GameGui::initializeLocalization() {
	const platform::Configuration& config = this->deps_.config;

	this->languageManager_ = std::make_unique<LanguageManager>(this->deps_.fileSystem);
	if (!this->languageManager_->initialize())
		return false;

	this->resolutionManager_ = std::make_unique<ResolutionManager>(this->deps_.fileSystem, *this->dataManager_, [this](std::string_view text) -> void { this->reportStatus(text); });
	if (!this->resolutionManager_->initialize() || !this->resolutionManager_->setResolution(config.canvasWidth, config.canvasHeight)) {
		LOG_ERROR(CATEGORY_GUI, "Failed to set the MyGUI resolution.");
		return false;
	}

	this->fontManager_ = std::make_unique<FontManager>(*this->renderManager_, *this->resolutionManager_, this->deps_.fileSystem, this->deps_.cache, [this](std::string_view text) -> void { this->reportStatus(text); });
	if (!this->fontManager_->initialize() || !this->fontManager_->loadFontXml(DEFAULT_FONTS_XML)) {
		LOG_ERROR(CATEGORY_GUI, "Failed to load the MyGUI fonts.");
		return false;
	}

	this->resources_ = std::make_unique<ResourceCatalog>(*this->dataManager_, *this->fontManager_, this->deps_.fileSystem);
	this->preview_ = std::make_unique<ResourcePreview>(*this->renderManager_, this->deps_.renderer);

	return true;
}

bool gamegui::GameGui::initializeBackground() {
	this->backgroundHelper_ = std::make_unique<BackgroundImageHelper>(this->deps_.renderer.getResourceManager(), this->deps_.fileSystem);
	if (!this->backgroundHelper_->initialize()) {
		LOG_ERROR(CATEGORY_GUI, "Failed to initialize the background image helper.");
		return false;
	}

	this->backgroundHelper_->apply(BackgroundSettings{});
	return true;
}

void gamegui::GameGui::setBackground(const BackgroundSettings& settings) {
	if (this->backgroundHelper_)
		this->backgroundHelper_->apply(settings);
}

void gamegui::GameGui::setBackgroundSuspended(bool suspended) {
	if (this->backgroundHelper_)
		this->backgroundHelper_->setSuspended(suspended);
}

gamegui::GameGui::~GameGui() {
	this->shutdown();
}

bool gamegui::GameGui::initialize() {
	FreeImage_Initialise();
	this->freeImageStarted_ = true;

	if (!this->initializeLogging()) return false;
	if (!this->initializeRendering()) return false;
	if (!this->initializeGui()) return false;
	if (!this->initializeBlurring()) return false;
	if (!this->loadResourceFiles()) return false;
	if (!this->initializeLocalization()) return false;
	if (!this->initializeBackground()) return false;

	return true;
}

void gamegui::GameGui::shutdown() {
	this->backgroundHelper_.reset();

	if (this->fontManager_)
		this->fontManager_->cleanup();

	if (this->blurRegistry_)
		this->blurRegistry_->unregisterFactories();

	if (this->gui_) {
		this->gui_->shutdown();
		this->gui_.reset();
	}

	this->blurRegistry_.reset();
	this->blurRenderer_.reset();
	this->blurManager_.reset();
	this->preview_.reset();
	this->resources_.reset();
	this->fontManager_.reset();
	this->languageManager_.reset();
	this->resolutionManager_.reset();

	this->renderView_.reset();
	this->renderTargetWidth_ = 0;
	this->renderTargetHeight_ = 0;

	if (this->renderManager_) {
		this->renderManager_->shutdown();
		this->renderManager_.reset();
	}

	this->dataManager_.reset();
	this->logManager_.reset();
	this->logSource_.reset();

	if (this->freeImageStarted_) {
		FreeImage_DeInitialise();
		this->freeImageStarted_ = false;
	}
}

std::unique_ptr<gamegui::JsonGuiInstance> gamegui::GameGui::createJsonGuiInstance(GuiSettings settings) {
	GuiContext context = {
		.fileSystem = this->deps_.fileSystem,
		.events = this->eventQueue_,
		.containers = this->containers_,
		.effects = this->effects_,
		.shapes = this->shapes_,
		.previews = this->previews_,
		.canvasWidth = this->renderTargetWidth_,
		.canvasHeight = this->renderTargetHeight_
	};

	return std::make_unique<JsonGuiInstance>(this->nextGuiId_++, std::move(settings), std::move(context));
}

std::unique_ptr<gamegui::LayoutGuiInstance> gamegui::GameGui::createLayoutGuiInstance(const std::string& layout, bool destroyOnClose, GuiSettings settings) {
	GuiContext context = {
		.fileSystem = this->deps_.fileSystem,
		.events = this->eventQueue_,
		.containers = this->containers_,
		.effects = this->effects_,
		.shapes = this->shapes_,
		.previews = this->previews_,
		.canvasWidth = this->renderTargetWidth_,
		.canvasHeight = this->renderTargetHeight_
	};

	auto gui = std::make_unique<LayoutGuiInstance>(this->nextGuiId_++, std::move(settings), std::move(context), destroyOnClose);
	if (!gui->load(layout))
		return nullptr;

	return gui;
}

std::string gamegui::GameGui::translateTags(const std::string& text) const {
	return MyGUI::LanguageManager::getInstance().replaceTags(text).asUTF8();
}

std::pair<int, int> gamegui::GameGui::computeTextSize(const std::string& text, const std::string& fontName, int maxWidth) const {
	constexpr float VIEW_HEIGHT = 720.0f;
	constexpr int COLOUR_CODE_LENGTH = 7; // #RRGGBB

	MyGUI::FontManager& fonts = MyGUI::FontManager::getInstance();
	MyGUI::IFont* font = fonts.getByName(fontName);
	if (!font)
		font = fonts.getByName(fonts.getDefaultFont());

	if (!font || this->renderTargetHeight_ == 0)
		return { 0, 0 };

	const float scale = static_cast<float>(this->renderTargetHeight_) / VIEW_HEIGHT;
	const float limit = static_cast<float>(maxWidth) * scale;

	const auto isHexDigit = [](MyGUI::Char character) -> bool {
		return (character >= '0' && character <= '9') || (character >= 'a' && character <= 'f') || (character >= 'A' && character <= 'F');
	};

	const auto advance = [font](MyGUI::Char character) -> float {
		const MyGUI::GlyphInfo* glyph = font->getGlyphInfo(character);
		return glyph ? glyph->advance : 0.0f;
	};

	const MyGUI::UString translated = MyGUI::LanguageManager::getInstance().replaceTags(text);
	const auto& characters = translated.asUTF32();

	float widest = 0.0f;
	float lineWidth = 0.0f;
	float wordWidth = 0.0f;
	int lines = 1;

	// A word moves to the next line when it does not fit on this one.
	const auto endWord = [&]() -> void {
		if (limit > 0.0f && lineWidth > 0.0f && lineWidth + wordWidth > limit) {
			widest = std::max(widest, lineWidth);
			lineWidth = 0.0f;
			++lines;
		}

		lineWidth += wordWidth;
		wordWidth = 0.0f;
	};

	for (size_t index = 0; index < characters.size(); ++index) {
		const MyGUI::Char character = characters[index];

		// A colour code takes no room.
		if (character == '#' && index + COLOUR_CODE_LENGTH <= characters.size()) {
			bool isCode = true;
			for (size_t offset = 1; offset < COLOUR_CODE_LENGTH; ++offset)
				isCode = isCode && isHexDigit(characters[index + offset]);

			if (isCode) {
				index += COLOUR_CODE_LENGTH - 1;
				continue;
			}
		}

		if (character == '\n') {
			endWord();
			widest = std::max(widest, lineWidth);
			lineWidth = 0.0f;
			++lines;
		} else if (character == ' ') {
			endWord();
			lineWidth += advance(character);
		} else {
			wordWidth += advance(character);
		}
	}

	endWord();
	widest = std::max(widest, lineWidth);

	const float height = static_cast<float>(lines * font->getDefaultHeight());
	return { static_cast<int>(widest / scale), static_cast<int>(height / scale) };
}

void gamegui::GameGui::injectMouseMove(int x, int y) {
	if (!this->isBusy_)
		MyGUI::InputManager::getInstance().injectMouseMove(x, y, this->mouseWheel_);
}

void gamegui::GameGui::injectMouseButton(int x, int y, PointerButton button, bool pressed) {
	if (this->isBusy_)
		return;

	MyGUI::MouseButton id = MyGUI::MouseButton::Left;
	if (button == PointerButton::Right)
		id = MyGUI::MouseButton::Right;
	else if (button == PointerButton::Middle)
		id = MyGUI::MouseButton::Middle;

	MyGUI::InputManager& input = MyGUI::InputManager::getInstance();
	if (pressed)
		input.injectMousePress(x, y, id);
	else
		input.injectMouseRelease(x, y, id);
}

void gamegui::GameGui::injectMouseWheel(int x, int y, int delta) {
	if (this->isBusy_)
		return;

	this->mouseWheel_ += delta;
	MyGUI::InputManager::getInstance().injectMouseMove(x, y, this->mouseWheel_);
}

void gamegui::GameGui::injectKeyPress(int scanCode, uint32_t character) {
	if (!this->isBusy_)
		MyGUI::InputManager::getInstance().injectKeyPress(MyGUI::KeyCode::Enum(scanCode), character);
}

void gamegui::GameGui::injectKeyRelease(int scanCode) {
	if (!this->isBusy_)
		MyGUI::InputManager::getInstance().injectKeyRelease(MyGUI::KeyCode::Enum(scanCode));
}

void gamegui::GameGui::injectModifiers(bool shift, bool control) {
	if (this->isBusy_)
		return;

	MyGUI::InputManager& input = MyGUI::InputManager::getInstance();

	if (shift != this->isShiftDown_) {
		this->isShiftDown_ = shift;
		if (shift)
			input.injectKeyPress(MyGUI::KeyCode::LeftShift);
		else
			input.injectKeyRelease(MyGUI::KeyCode::LeftShift);
	}

	if (control != this->isControlDown_) {
		this->isControlDown_ = control;
		if (control)
			input.injectKeyPress(MyGUI::KeyCode::LeftControl);
		else
			input.injectKeyRelease(MyGUI::KeyCode::LeftControl);
	}
}

void gamegui::GameGui::reportStatus(std::string_view text) {
	const std::scoped_lock lock(this->statusMutex_);
	if (this->statusSink_)
		this->statusSink_(text);
}

void gamegui::GameGui::loadModContent(const std::string& contentPath, bool reload) {
	this->effects_.loadModEffects(contentPath, reload);

	if (const std::optional<std::filesystem::path> banks = this->deps_.fileSystem.resolve(contentPath + "/Data/Audio/Banks"))
		this->deps_.audio.loadBanks(*banks);
}

void gamegui::GameGui::setStatusSink(base::StatusSink sink) {
	const std::scoped_lock lock(this->statusMutex_);
	this->statusSink_ = std::move(sink);
}

bool gamegui::GameGui::setCanvasSize(uint32_t width, uint32_t height, bool matchResolution) {
	if (width == 0 || height == 0 || !this->renderView_)
		return false;

	if (width != this->renderTargetWidth_ || height != this->renderTargetHeight_) {
		if (!this->createRenderTarget(width, height) || !this->blurManager_->resize(width, height)) {
			LOG_ERROR(CATEGORY_GUI, "Failed to resize the canvas to {}x{}.", width, height);
			return false;
		}
	}

	if (matchResolution)
		return this->setResolution(width, height);

	return true;
}

bool gamegui::GameGui::setResolution(uint32_t width, uint32_t height) {
	const uint32_t previousWidth = this->resolutionManager_->getResolutionWidth();
	const uint32_t previousHeight = this->resolutionManager_->getResolutionHeight();

	if (!this->resolutionManager_->setResolution(width, height))
		return false;

	// The fonts follow the resolution; nothing to reload when the same one stays.
	if (previousWidth == this->resolutionManager_->getResolutionWidth() && previousHeight == this->resolutionManager_->getResolutionHeight())
		return true;

	return this->fontManager_->reloadFonts();
}

void gamegui::GameGui::render() {
	if (!this->renderView_)
		return;

	constexpr float CLEAR_COLOR[4] = { 0.498f, 1.0f, 0.831f, 1.0f };
	this->deps_.renderer.getD3D11Device().getDeviceContext1()->ClearRenderTargetView(this->renderView_->getRenderTargetView(), CLEAR_COLOR);

	this->backgroundHelper_->render(this->renderView_, static_cast<float>(this->renderTargetWidth_), static_cast<float>(this->renderTargetHeight_));

	this->blurManager_->captureAndBlur(this->renderView_);
	this->blurRegistry_->updateAllInstances(this->blurManager_->getResultShaderResourceView(), static_cast<int>(this->renderTargetWidth_), static_cast<int>(this->renderTargetHeight_));

	this->fontManager_->flushPendingGlyphs();
	this->renderManager_->drawOneFrame();
}
