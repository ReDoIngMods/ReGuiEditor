#pragma once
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
	class FileSystem;
}

namespace gamegui {
	class GameGui final {
	public:
		struct Deps {
			rend::Renderer& renderer;
			platform::FileSystem& fileSystem;
			base::ICache& cache;
			const platform::Configuration& config;
			base::StatusSink status;
		};
	private:
		static constexpr const char* DEFAULT_FONTS_XML = "$GAME_DATA/Gui/Language/English/Fonts.xml";
		static constexpr const char* BACKGROUND_TEXTURE = "gui_loadingscreen_creative.png";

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

		// Where progress texts go. Replaceable from any thread, e.g. by a dialog that shows resource names while a resolution loads.
		std::mutex statusMutex_;
		base::StatusSink statusSink_;
		std::atomic<bool> isBusy_ = false;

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

		std::unique_ptr<BlurManager> blurManager_;
		std::unique_ptr<BlurrySubSkinRenderer> blurRenderer_;
		std::unique_ptr<BlurrySubSkinRegistry> blurRegistry_;
		std::unique_ptr<BackgroundImageHelper> backgroundHelper_;

		GuiEventQueue eventQueue_;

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
		explicit GameGui(Deps deps) : deps_(std::move(deps)), statusSink_(deps_.status) {}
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

		[[nodiscard]] std::unique_ptr<JsonGuiInstance> createJsonGuiInstance(GuiSettings settings);
		void dispatchPendingEvents() { this->eventQueue_.dispatch(); }

		// Set while a canvas or resolution change runs on another thread. Nothing else may use the GUI then, so the update loop
		// and the renderer check this and skip.
		void setBusy(bool busy) { this->isBusy_.store(busy); }
		[[nodiscard]] bool isBusy() const { return this->isBusy_.load(); }

		void setStatusSink(base::StatusSink sink);

		[[nodiscard]] uint32_t getRenderTargetWidth() const { return this->renderTargetWidth_; }
		[[nodiscard]] uint32_t getRenderTargetHeight() const { return this->renderTargetHeight_; }
		[[nodiscard]] const rend::ShaderResourceView* getRenderShaderResourceView() const { return this->renderView_.get(); }
		[[nodiscard]] BackgroundImageHelper* getBackgroundImageHelper() const { return this->backgroundHelper_.get(); }
	};
}
