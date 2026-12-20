#pragma once
#include <Base/Json/JSONArchive.hpp>
#include <Base/Json/JSONConvert.hpp> // VCIC-Excluded
#include <Base/Json/JSONSerializable.hpp>

#include <string>
#include <unordered_map>
#include <vector>

namespace platform {
	// The editor's settings, saved as JSON. Every field has a default, so older files keep working.
	struct Configuration final : base::JSONFieldSerializable {
		int canvasWidth = 1920;
		int canvasHeight = 1080;

		bool showHotReloadToasts = true;

		int fontSize = 12;

		// The picture behind the canvas: "game" (the loading screen of the game), "image", "video" or "color".
		std::string backgroundMode = "game";
		std::string backgroundImage; // Path of the picture file for "image".
		std::string backgroundVideo; // Path of the video file for "video"; it loops and has no sound.
		std::string backgroundFit = "contain"; // "contain" (bars), "cover" (cropped) or "stretch".
		int backgroundDim = 0; // Percent: how far the picture is darkened.
		std::string backgroundColor = "#000000"; // The bars of "contain", and the whole background for "color".
		bool backgroundPauseUnfocused = true; // A video stands still while the editor is not the active window.
		int backgroundVideoMaxHeight = 1080; // Rows: a taller video is scaled down to this to save CPU.

		// Viewport: what the editor starts with
		bool showGrid = true;
		bool snapToGrid = true;
		bool showSnapGrid = true;
		int snapGridSize = 5; // In layout units; the default grid step of the MyGUI LayoutEditor.
		bool matchResolution = false;

		// The MCP server lets other programs, like an AI assistant, control the editor. It listens on this machine only.
		bool mcpEnabled = false;
		int mcpPort = 8765;

		// The game's GUI sounds, such as button clicks. They play while Test Mode is open.
		bool soundEnabled = true;
		int soundVolume = 60; // Percent

		int consoleFontSize = 13;
		int consoleMaxEntries = 5000;
		bool consoleWordWrap = false;
		bool consoleShowTimestamps = true;
		bool consoleAutoScroll = true;

		// The window as it was left: Qt's saved geometry and dock state, in base64. Empty = the default layout.
		std::string windowGeometry;
		std::string windowState;

		// Whether the start screen opens when the editor starts. It is always under Help > Start Screen.
		bool showStartScreen = true;

		// The ids of the addons the user turned off. An addon that is not listed is on.
		std::vector<std::string> disabledAddons;

		// The preset the video converter starts from: "small", "balanced" or "high".
		std::string videoPreset = "balanced";

		// The layouts opened or saved lately, newest first.
		std::vector<std::string> recentLayouts;

		// Command id -> shortcuts. A command that is listed with no shortcuts is unbound; a missing one keeps its default.
		std::unordered_map<std::string, std::vector<std::string>> keybindings;
	protected:
		void bind(base::JSONArchive& archive) override {
			archive.optional("canvasWidth", this->canvasWidth);
			archive.optional("canvasHeight", this->canvasHeight);
			archive.optional("showHotReloadToasts", this->showHotReloadToasts);
			archive.optional("fontSize", this->fontSize);
			archive.optional("backgroundMode", this->backgroundMode);
			archive.optional("backgroundImage", this->backgroundImage);
			archive.optional("backgroundVideo", this->backgroundVideo);
			archive.optional("backgroundFit", this->backgroundFit);
			archive.optional("backgroundDim", this->backgroundDim);
			archive.optional("backgroundColor", this->backgroundColor);
			archive.optional("backgroundPauseUnfocused", this->backgroundPauseUnfocused);
			archive.optional("backgroundVideoMaxHeight", this->backgroundVideoMaxHeight);
			archive.optional("showGrid", this->showGrid);
			archive.optional("snapToGrid", this->snapToGrid);
			archive.optional("showSnapGrid", this->showSnapGrid);
			archive.optional("snapGridSize", this->snapGridSize);
			archive.optional("matchResolution", this->matchResolution);
			archive.optional("mcpEnabled", this->mcpEnabled);
			archive.optional("mcpPort", this->mcpPort);
			archive.optional("soundEnabled", this->soundEnabled);
			archive.optional("soundVolume", this->soundVolume);
			archive.optional("consoleFontSize", this->consoleFontSize);
			archive.optional("consoleMaxEntries", this->consoleMaxEntries);
			archive.optional("consoleWordWrap", this->consoleWordWrap);
			archive.optional("consoleShowTimestamps", this->consoleShowTimestamps);
			archive.optional("consoleAutoScroll", this->consoleAutoScroll);
			archive.optional("windowGeometry", this->windowGeometry);
			archive.optional("windowState", this->windowState);
			archive.optional("showStartScreen", this->showStartScreen);
			archive.optional("disabledAddons", this->disabledAddons);
			archive.optional("videoPreset", this->videoPreset);
			archive.optional("recentLayouts", this->recentLayouts);
			archive.optional("keybindings", this->keybindings);
		}
	};
}
