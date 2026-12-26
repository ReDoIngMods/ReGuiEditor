#pragma once
#include "Background/BackgroundImageHelper.hpp"
#include "Backend/MyGuiRenderManager.hpp"
#include "Blur/BlurManager.hpp"
#include "Blur/BlurrySubSkinRegistry.hpp"
#include "Blur/BlurrySubSkinRenderer.hpp"
#include "Content/DataManager.hpp"
#include "Content/KeyBindings.hpp"
#include "Content/LanguageManager.hpp"
#include "Content/ResolutionManager.hpp"
#include "Fonts/FontManager.hpp"
#include "Resources/ResourceCatalog.hpp"
#include "Resources/ResourcePreview.hpp"
#include "Containers/ContainerRegistry.hpp"
#include <Effects/EffectSystem.hpp>
#include "Preview/PreviewRenderer.hpp"
#include "Preview/ShapeLibrary.hpp"
#include "JsonGui/JsonGuiInstance.hpp"
#include "JsonGui/JsonGuiTypes.hpp"
#include "LayoutGui/LayoutGuiInstance.hpp"
#include "LogListener.hpp"

#include <Base/Cache/ICache.hpp>
#include <Base/Status/StatusSink.hpp>

#include <Platform/Config/Configuration.hpp>

#include <Render/Renderer.hpp>
#include <Render/Resources/RenderView.hpp>
#include <Render/Resources/ShaderResourceView.hpp>

#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_LogManager.h>
#include <MyGui/MyGUI_LogSource.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>
#include <vector>

namespace platform {
	class AudioEngine;
	class FileSystem;
}

namespace gamegui {
	enum class PointerButton {
		Left,
		Right,
		Middle
	};

	class GameGui final {
	public:
		struct Deps {
			rend::Renderer& renderer;
			platform::FileSystem& fileSystem;
			base::ICache& cache;
			const platform::Configuration& config;
			platform::AudioEngine& audio;
			base::StatusSink status;
		};
	private:
		static constexpr const char* DEFAULT_FONTS_XML = "$GAME_DATA/Gui/Language/English/Fonts.xml";

		static constexpr auto SEARCH_DIRECTORIES = std::to_array<const char*>({
			"$GAME_DATA/Gui",
			"$GAME_DATA/Gui/Editor",
			"$GAME_DATA/Gui/AssetIcons",
			"$GAME_DATA/Gui/Fonts",
			"$GAME_DATA/Gui/MyGUI_Media",
			"$GAME_DATA/Gui/Beacon",
			"$GAME_DATA/Gui/EnemyMarkers",
			"$GAME_DATA/Gui/Handbook",
			"$GAME_DATA/Gui/LostItem",
			"$GAME_DATA/Gui/QuestMarker",
			"$GAME_DATA/Gui/QuestPins",
			"$GAME_DATA/Gui/Waypoint"
		});

		static constexpr auto RECURSIVE_SEARCH_DIRECTORIES = std::to_array<const char*>({
			"$CHALLENGE_DATA/Gui",
			"$SURVIVAL_DATA/Gui"
		});

		static constexpr auto RESOURCE_FILES = std::to_array<const char*>({
			"$GAME_DATA/Gui/ScrapMekSkin.xml",
			"$GAME_DATA/Gui/ScrapMekTemplate.xml",
			"$GAME_DATA/Gui/IconMap.xml",
			"$GAME_DATA/Gui/ToolIconMap.xml",
			"$GAME_DATA/Gui/Rotations.xml",

			"$GAME_DATA/Gui/MyGUI_Media/MyGUI_CommonSkins.xml",
			"$GAME_DATA/Gui/MyGUI_Media/MyGUI_BlackOrangeTheme.xml",

			"$GAME_DATA/Gui/MyGUI_Media/MyGUI_Layers.xml",
			"$GAME_DATA/Gui/GuiSettings.xml",
			"$GAME_DATA/Gui/EditorSkin.xml",
			"$GAME_DATA/Gui/EditorTemplates.xml",
			"$GAME_DATA/Gui/PolygonalSkin.xml",

			"IconMapChallenge.xml",
			"IconMapSurvival.xml"
		});

		Deps deps_;
		KeyBindings keyBindings_;

		// Where progress texts go. Replaceable from any thread, e.g. by a dialog that shows resource names while a resolution loads.
		std::mutex statusMutex_;
		base::StatusSink statusSink_;
		std::atomic<bool> isBusy_ = false;
		std::atomic<uint32_t> nextGuiId_ = 1;

		void reportStatus(std::string_view text);

		LogListener logListener_;
		std::unique_ptr<MyGUI::LogSource> logSource_;
		std::unique_ptr<MyGUI::LogManager> logManager_;

		std::unique_ptr<DataManager> dataManager_;
		std::unique_ptr<MyGuiRenderManager> renderManager_;
		std::unique_ptr<MyGUI::Gui> gui_;

		std::unique_ptr<ResolutionManager> resolutionManager_;
		std::unique_ptr<LanguageManager> languageManager_;
		std::unique_ptr<FontManager> fontManager_;
		std::unique_ptr<ResourceCatalog> resources_;
		std::unique_ptr<ResourcePreview> preview_;

		std::unique_ptr<BlurManager> blurManager_;
		std::unique_ptr<BlurrySubSkinRenderer> blurRenderer_;
		std::unique_ptr<BlurrySubSkinRegistry> blurRegistry_;
		std::unique_ptr<BackgroundImageHelper> backgroundHelper_;

		GuiEventQueue eventQueue_;
		ContainerRegistry containers_;
		ShapeLibrary shapes_{ deps_.fileSystem };
		PreviewRenderer previews_{ deps_.renderer.getResourceManager(), deps_.fileSystem };
		effects::EffectSystem effects_{ deps_.fileSystem, deps_.audio, [this](const std::string& texture) -> void { if (this->renderManager_) this->renderManager_->markAdditive(texture); } };
		int mouseWheel_ = 0;
		bool isShiftDown_ = false;
		bool isControlDown_ = false;

		rend::RenderViewHandle renderView_;
		uint32_t renderTargetWidth_ = 0;
		uint32_t renderTargetHeight_ = 0;

		bool freeImageStarted_ = false;

		bool createRenderTarget(uint32_t width, uint32_t height);

		bool initializeLogging();
		bool initializeRendering();
		bool initializeGui();
		bool initializeBlurring();
		bool loadResourceFiles();
		bool initializeLocalization();
		bool initializeBackground();
	public:
		explicit GameGui(Deps deps) : deps_(std::move(deps)), keyBindings_(deps_.fileSystem), statusSink_(deps_.status) {}
		~GameGui();

		GameGui(const GameGui&) = delete;
		GameGui& operator=(const GameGui&) = delete;

		[[nodiscard]] bool initialize();
		void shutdown();

		void render();

		// Resizes the canvas the GUI is drawn on. The MyGUI resolution (the skin and font set) is only re-picked to fit the new
		// size when `matchResolution` is set; otherwise it stays as it is.
		[[nodiscard]] bool setCanvasSize(uint32_t width, uint32_t height, bool matchResolution);

		// Picks the MyGUI resolution that fits the given size and reloads its skins and fonts. The canvas size does not change.
		[[nodiscard]] bool setResolution(uint32_t width, uint32_t height);

		[[nodiscard]] std::vector<std::pair<uint32_t, uint32_t>> getResolutions() const { return this->resolutionManager_ ? this->resolutionManager_->getResolutions() : std::vector<std::pair<uint32_t, uint32_t>>{}; }
		[[nodiscard]] uint32_t getResolutionWidth() const { return this->resolutionManager_ ? this->resolutionManager_->getResolutionWidth() : 0; }
		[[nodiscard]] uint32_t getResolutionHeight() const { return this->resolutionManager_ ? this->resolutionManager_->getResolutionHeight() : 0; }

		// The skins and fonts that can be used, and the resource files of mods.
		[[nodiscard]] ResourceCatalog& getResources() { return *this->resources_; }

		// Pictures of a skin or of a text in a font, for the lists where one is chosen.
		[[nodiscard]] ResourcePreview& getPreview() { return *this->preview_; }

		[[nodiscard]] platform::AudioEngine& getAudio() { return this->deps_.audio; }
		[[nodiscard]] effects::EffectSystem& getEffects() { return this->effects_; }

		// Draws the GUI the way render() does, and tells whether the picture is another one than the last time.

		// Reads the effects and the sound banks of a mod, so that its effects can be played. `contentPath` is the mod's content path, like $CONTENT_<id>.
		// `reload` reads what the mod got since (a converted video's soundtrack).
		void loadModContent(const std::string& contentPath, bool reload = false);

		// Has threads decode an image into the texture cache, so that showing it later does not stall the GUI. Returns at once.
		void warmTexture(const std::string& filename, bool keep) { if (this->renderManager_) this->renderManager_->warmTexture(filename, keep); }

		[[nodiscard]] std::unique_ptr<JsonGuiInstance> createJsonGuiInstance(GuiSettings settings);

		// Null if the file is not a layout.
		[[nodiscard]] std::unique_ptr<LayoutGuiInstance> createLayoutGuiInstance(const std::string& layout, bool destroyOnClose, GuiSettings settings);

		// The key the player bound to an action ("Use", "Create", ...), as it is written on screen.
		[[nodiscard]] std::string getKeyBinding(const std::string& action) { return this->keyBindings_.getName(action); }

		// Replaces the localisation tags (#{NAME}) of a text with what the current language says.
		[[nodiscard]] std::string translateTags(const std::string& text) const;

		// The folder of the current language's files, e.g. "English".
		[[nodiscard]] std::string getLanguageFolder() const { return this->languageManager_ ? this->languageManager_->getCurrentFolder() : std::string(); }

		// The size a text takes in a font, in the 720 units tall space of the scripts. A width of 0 keeps it on one line.
		[[nodiscard]] std::pair<int, int> computeTextSize(const std::string& text, const std::string& fontName, int maxWidth) const;

		[[nodiscard]] ContainerRegistry& getContainers() { return this->containers_; }

		// The mouse and the keyboard, for testing the GUI like the game. Positions are in canvas pixels; a key is its scan code
		// (DirectInput numbering) and the character it types, 0 for none.
		void injectMouseMove(int x, int y);
		void injectMouseButton(int x, int y, PointerButton button, bool pressed);
		void injectMouseWheel(int x, int y, int delta);
		void injectKeyPress(int scanCode, uint32_t character);
		void injectKeyRelease(int scanCode);
		// Shift and Control are not sent as keys; the GUI only asks whether they are down.
		void injectModifiers(bool shift, bool control);
		void dispatchPendingEvents() { this->eventQueue_.dispatch(); }

		// Set while a canvas or resolution change runs on another thread. Nothing else may use the GUI then, so the update loop
		// and the renderer check this and skip.
		void setBusy(bool busy) { this->isBusy_.store(busy); }
		[[nodiscard]] bool isBusy() const { return this->isBusy_.load(); }

		void setStatusSink(base::StatusSink sink);

		// Reads the canvas back as RGBA8, the top row first. False when there is no canvas.
		[[nodiscard]] bool captureCanvas(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height);

		[[nodiscard]] uint32_t getRenderTargetWidth() const { return this->renderTargetWidth_; }
		[[nodiscard]] uint32_t getRenderTargetHeight() const { return this->renderTargetHeight_; }
		[[nodiscard]] const rend::ShaderResourceView* getRenderShaderResourceView() const { return this->renderView_.get(); }
		[[nodiscard]] BackgroundImageHelper* getBackgroundImageHelper() const { return this->backgroundHelper_.get(); }

		// Changes the background of the canvas; the next frame that is drawn shows it.
		void setBackground(const BackgroundSettings& settings);

		// A video in the background stands still while suspended.
		void setBackgroundSuspended(bool suspended);

		// Whether the video in the background has a new picture. The viewport draws the GUI again for it, as it does for nothing else that moves by itself.
		[[nodiscard]] bool hasBackgroundFrame() const { return this->backgroundHelper_ && this->backgroundHelper_->hasNewFrame(); }
	};
}
