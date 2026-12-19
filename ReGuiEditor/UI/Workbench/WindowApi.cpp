#include "MainWindow.hpp"

#include "InputRecorder.hpp"
#include "UiApi.hpp"

#include <UI/Viewport/ViewportPanel.hpp>
#include <UI/Viewport/ViewportWidget.hpp>

#include <Base/Json/JSONValue.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Editor/Api/ApiHelpers.hpp>
#include <Editor/Commands/Command.hpp>
#include <Editor/Commands/CommandRegistry.hpp>
#include <Editor/Document/Document.hpp>

#include <GameGui/GameGui.hpp>

#include <Platform/Config/Config.hpp>
#include <Platform/FileSystem/FileSystem.hpp>

#include <Scripting/Api/ApiRegistry.hpp>

#include <QtCore/QBuffer>
#include <QtCore/QByteArray>
#include <QtCore/QCoreApplication>
#include <QtCore/QDeadlineTimer>
#include <QtCore/QString>
#include <QtGui/QColor>
#include <QtGui/QImage>
#include <QtGui/QPainter>

#include <Windows.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <format>
#include <string>
#include <vector>

using base::JSONArray;
using base::JSONObject;
using base::JSONValue;
using editor::ApiHelpers;
using scripting::ApiResult;

constexpr int MIN_CANVAS_SIDE = 64;
constexpr int MAX_CANVAS_SIDE = 8192;
constexpr double DEFAULT_SCREENSHOT_WIDTH = 1280.0;
constexpr int GUI_RELOAD_TIMEOUT_MILLISECONDS = 60 * 1000;

// The keys a script can press, by DirectInput scan code.
struct NamedKey {
	const char* name;
	int scanCode;
};

constexpr NamedKey NAMED_KEYS[] = {
	{ "escape", 1 }, { "backspace", 14 }, { "tab", 15 }, { "enter", 28 }, { "home", 199 }, { "up", 200 }, { "left", 203 },
	{ "right", 205 }, { "end", 207 }, { "down", 208 }, { "delete", 211 }
};

[[nodiscard]] static std::string encodePng(const QImage& image) {
	QByteArray bytes;
	QBuffer buffer(&bytes);
	(void)buffer.open(QIODevice::WriteOnly);
	(void)image.save(&buffer, "PNG");
	return std::string(bytes.constData(), static_cast<size_t>(bytes.size()));
}

[[nodiscard]] static QImage captureWindow(HWND window) {
	RECT rect = {};
	if (!GetWindowRect(window, &rect))
		return QImage();

	const int width = rect.right - rect.left;
	const int height = rect.bottom - rect.top;
	if (width <= 0 || height <= 0)
		return QImage();

	HDC screen = GetDC(nullptr);
	HDC memory = CreateCompatibleDC(screen);

	BITMAPINFO info = {};
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = width;
	info.bmiHeader.biHeight = -height;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;

	void* bits = nullptr;
	HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);

	QImage image;
	if (bitmap && bits) {
		HGDIOBJ previous = SelectObject(memory, bitmap);
		(void)PrintWindow(window, memory, PW_RENDERFULLCONTENT);
		image = QImage(static_cast<const uchar*>(bits), width, height, width * 4, QImage::Format_RGB32).copy();
		SelectObject(memory, previous);
	}

	if (bitmap)
		DeleteObject(bitmap);

	DeleteDC(memory);
	ReleaseDC(nullptr, screen);
	return image;
}

// Every window of the editor that is on the screen (the settings, a toast, a file picker), the main window at the back, on one picture of the desktop area they cover.
[[nodiscard]] static QImage captureAllWindows() {
	const DWORD processId = GetCurrentProcessId();

	// The z-order goes from the front to the back.
	std::vector<HWND> windows;
	for (HWND window = GetTopWindow(nullptr); window; window = GetWindow(window, GW_HWNDNEXT)) {
		DWORD owner = 0;
		GetWindowThreadProcessId(window, &owner);
		if (owner != processId || !IsWindowVisible(window) || IsIconic(window))
			continue;

		RECT rect = {};
		if (GetWindowRect(window, &rect) && rect.right > rect.left && rect.bottom > rect.top)
			windows.push_back(window);
	}

	if (windows.empty())
		return QImage();

	RECT bounds = { LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };
	for (HWND window : windows) {
		RECT rect = {};
		GetWindowRect(window, &rect);
		bounds.left = std::min(bounds.left, rect.left);
		bounds.top = std::min(bounds.top, rect.top);
		bounds.right = std::max(bounds.right, rect.right);
		bounds.bottom = std::max(bounds.bottom, rect.bottom);
	}

	QImage image(static_cast<int>(bounds.right - bounds.left), static_cast<int>(bounds.bottom - bounds.top), QImage::Format_ARGB32);
	image.fill(QColor(0x10, 0x11, 0x14));

	QPainter painter(&image);
	for (auto window = windows.rbegin(); window != windows.rend(); ++window) {
		RECT rect = {};
		GetWindowRect(*window, &rect);
		painter.drawImage(static_cast<int>(rect.left - bounds.left), static_cast<int>(rect.top - bounds.top), captureWindow(*window));
	}

	return image;
}

[[nodiscard]] static JSONValue sizeToJson(int width, int height) {
	JSONObject object;
	object["width"] = JSONValue(width);
	object["height"] = JSONValue(height);
	return JSONValue(std::move(object));
}

void ui::MainWindow::saveRecording() {
	std::string path;
	std::string error;
	if (!this->recorder_->isRecording()) {
		this->toasts_.show(Toasts::Type::Error, "Could not save the recording", "Nothing is being recorded.");
		return;
	}

	// The picture of the window as it ended, next to the recording: it shows what was on the screen.
	const QImage image = captureAllWindows();
	if (this->recorder_->stop(path, error)) {
		if (!image.isNull())
			(void)image.save(QString::fromStdString(path + ".png"));

		this->toasts_.show(Toasts::Type::Info, "Recording saved", QString::fromStdString(path));
	} else {
		this->toasts_.show(Toasts::Type::Error, "Could not save the recording", QString::fromStdString(error));
	}

	// The next session starts from the layout as it is now.
	(void)this->recorder_->start(error);
	this->deps_.commands.onStateChanged.emit();
}

void ui::MainWindow::replayLastRecording() {
	std::string error;
	if (!this->recorder_->replay(this->recorder_->getLastPath(), 1.0, error))
		this->toasts_.show(Toasts::Type::Error, "Could not replay", QString::fromStdString(error));
}

void ui::MainWindow::registerApi(scripting::ApiRegistry& api) {
	editor::CommandRegistry& commands = this->deps_.commands;
	gamegui::GameGui& gameGui = this->deps_.gameGui;
	platform::Config& config = this->deps_.config;
	ViewportWidget* viewport = this->viewport_->getViewportWidget();

	// A checkable command is toggled until it shows what is wanted.
	const auto setChecked = [&commands](const char* id, bool wanted) -> void {
		const editor::Command* command = commands.find(id);
		if (command && command->isChecked && command->isChecked() != wanted)
			command->execute();
	};
	const auto isChecked = [&commands](const char* id) -> bool {
		const editor::Command* command = commands.find(id);
		return command && command->isChecked && command->isChecked();
	};

	const auto describeView = [this, &gameGui, viewport, isChecked]() -> JSONValue {
		JSONObject view;
		view["zoomPercent"] = JSONValue(viewport->getZoomPercent());
		view["canvas"] = sizeToJson(static_cast<int>(gameGui.getRenderTargetWidth()), static_cast<int>(gameGui.getRenderTargetHeight()));
		view["resolution"] = sizeToJson(static_cast<int>(gameGui.getResolutionWidth()), static_cast<int>(gameGui.getResolutionHeight()));
		view["showGrid"] = JSONValue(isChecked("view.showGrid"));
		view["snapToGrid"] = JSONValue(isChecked("view.snapToGrid"));
		view["showSnapGrid"] = JSONValue(isChecked("view.showSnapGrid"));
		view["matchResolution"] = JSONValue(isChecked("view.matchResolution"));
		view["livePreview"] = JSONValue(isChecked("view.livePreview"));
		view["testMode"] = JSONValue(isChecked("view.testMode"));
		view["snapGridSize"] = JSONValue(this->deps_.config.get().snapGridSize);
		return JSONValue(std::move(view));
	};

	const std::string viewType = "{ zoomPercent: integer, canvas: { width: integer, height: integer }, resolution: { width: integer, height: integer }, showGrid: boolean, snapToGrid: boolean, showSnapGrid: boolean, matchResolution: boolean, livePreview: boolean, testMode: boolean, snapGridSize: integer }";

	ApiHelpers::add(api, "app.info", "The editor's version, its window and which panels are showing.", {},
		"{ version: string, title: string, window: { width: integer, height: integer, isActive: boolean }, panels: table<string, boolean> }", "", true, false,
		[this, &commands](const JSONValue&) -> ApiResult {
			JSONObject panels;
			for (const char* id : { "panel.explorer", "panel.properties", "panel.output" }) {
				const editor::Command* command = commands.find(id);
				panels[id] = JSONValue(command && command->isChecked && command->isChecked());
			}

			JSONObject window;
			window["width"] = JSONValue(this->width());
			window["height"] = JSONValue(this->height());
			window["isActive"] = JSONValue(this->isActiveWindow());

			JSONObject info;
			info["version"] = JSONValue(scripting::EDITOR_VERSION);
			info["title"] = JSONValue(this->windowTitle().toStdString());
			info["window"] = JSONValue(std::move(window));
			info["panels"] = JSONValue(std::move(panels));
			return ApiResult::ok(JSONValue(std::move(info)));
		});

	ApiHelpers::add(api, "recorder.state", "Whether the editor is recording or replaying mouse and keyboard input.", {}, "{ recording: boolean, replaying: boolean, events: integer, position: integer, last?: string }", "", true, false,
		[this](const JSONValue&) -> ApiResult {
			JSONObject object;
			object["recording"] = JSONValue(this->recorder_->isRecording());
			object["replaying"] = JSONValue(this->recorder_->isReplaying());
			object["events"] = JSONValue(static_cast<double>(this->recorder_->getEventCount()));
			object["position"] = JSONValue(static_cast<double>(this->recorder_->getReplayPosition()));
			if (!this->recorder_->getLastPath().empty())
				object["last"] = JSONValue(this->recorder_->getLastPath());

			return ApiResult::ok(JSONValue(std::move(object)));
		});

	ApiHelpers::add(api, "recorder.start", "Starts a new input session: the layout as it is now is kept and what was recorded before is dropped. The editor also starts one whenever a layout is opened.", {}, "", "", false, false,
		[this](const JSONValue&) -> ApiResult {
			std::string error;
			return this->recorder_->start(error) ? ApiResult::ok() : ApiResult::fail(error);
		});

	ApiHelpers::add(api, "recorder.stop", "Saves the input recorded since the session started as a .rgrec file (the same as F9); a picture of the window as it ended is saved next to it as a PNG.", {}, "{ path: string }", "", false, false,
		[this](const JSONValue&) -> ApiResult {
			if (!this->recorder_->isRecording())
				return ApiResult::fail("Nothing is being recorded.");

			this->saveRecording();
			JSONObject object;
			object["path"] = JSONValue(this->recorder_->getLastPath());
			return ApiResult::ok(JSONValue(std::move(object)));
		});

	ApiHelpers::add(api, "recorder.replay", "Plays a recording back into the editor: the layout it started from is opened and the input is sent to the windows. It runs on its own; poll recorder.state until `replaying` is false.",
		{ ApiHelpers::param("path", "string", "The .rgrec file; the last recording when left out.", false), ApiHelpers::param("speed", "number", "1 plays in real time, 2 twice as fast.", false) },
		"", "", false, false,
		[this](const JSONValue& arguments) -> ApiResult {
			std::string path = ApiHelpers::getString(arguments, "path");
			if (path.empty())
				path = this->recorder_->getLastPath();

			std::string error;
			return this->recorder_->replay(path, ApiHelpers::getNumber(arguments, "speed", 1.0), error) ? ApiResult::ok() : ApiResult::fail(error);
		});

	ApiHelpers::add(api, "recorder.cancel", "Stops a replay that is running.", {}, "", "", false, false,
		[this](const JSONValue&) -> ApiResult {
			this->recorder_->cancelReplay();
			return ApiResult::ok();
		});

	ApiHelpers::add(api, "app.toast", "Shows a notification in the corner of the editor.",
		{ ApiHelpers::param("title", "string", "The heading."), ApiHelpers::param("message", "string", "The text.", false), ApiHelpers::param("type", "string", "The kind.", false, { "info", "warning", "error" }) },
		"", "", false, false,
		[this](const JSONValue& arguments) -> ApiResult {
			const std::string type = ApiHelpers::getString(arguments, "type", "info");
			this->toasts_.show(type == "error" ? Toasts::Type::Error : type == "warning" ? Toasts::Type::Warning : Toasts::Type::Info,
				QString::fromStdString(ApiHelpers::getString(arguments, "title")), QString::fromStdString(ApiHelpers::getString(arguments, "message")));
			return ApiResult::ok();
		});

	ApiHelpers::add(api, "recent.list", "The layouts opened or saved lately, newest first.", {}, "string[]", "", true, false,
		[this](const JSONValue&) -> ApiResult {
			JSONArray entries;
			for (const std::filesystem::path& entry : this->recentFiles_.getEntries())
				entries.push_back(JSONValue(entry.generic_string()));

			return ApiResult::ok(JSONValue(std::move(entries)));
		});

	ApiHelpers::add(api, "recent.clear", "Empties the list of recent layouts.", {}, "", "", false, false,
		[this](const JSONValue&) -> ApiResult {
			this->recentFiles_.clear();
			return ApiResult::ok();
		});

	ApiHelpers::add(api, "view.get", "The viewport: zoom, canvas size, MyGUI resolution and the toggles.", {}, viewType, "", true, false,
		[describeView](const JSONValue&) -> ApiResult { return ApiResult::ok(describeView()); });

	ApiHelpers::add(api, "view.set", "Changes the viewport. Everything is optional; give what should change. Canvas and resolution changes reload the GUI and can take a moment.",
		{ ApiHelpers::param("canvasWidth", "integer", "The canvas width in pixels, 64 to 8192; needs canvasHeight.", false),
		  ApiHelpers::param("canvasHeight", "integer", "The canvas height in pixels, 64 to 8192; needs canvasWidth.", false),
		  ApiHelpers::param("resolutionWidth", "integer", "The MyGUI resolution (the skin and font set); needs resolutionHeight. See view.get for the current one.", false),
		  ApiHelpers::param("resolutionHeight", "integer", "The MyGUI resolution's height.", false),
		  ApiHelpers::param("matchResolution", "boolean", "Pick the MyGUI resolution that fits the canvas on its own.", false),
		  ApiHelpers::param("showGrid", "boolean", "The checkerboard behind the canvas.", false),
		  ApiHelpers::param("snapToGrid", "boolean", "Snap dragged widgets to the grid.", false),
		  ApiHelpers::param("showSnapGrid", "boolean", "Draw the snap grid while snapping.", false),
		  ApiHelpers::param("livePreview", "boolean", "Run scripts' GUIs continuously in the viewport.", false),
		  ApiHelpers::param("testMode", "boolean", "Open or close the Test Mode window, where the GUI works like in the game.", false),
		  ApiHelpers::param("zoom", "string", "Zoom the view.", false, { "in", "out", "reset", "fit" }),
		  ApiHelpers::param("resetPan", "boolean", "Move the view back to the middle.", false) },
		viewType, "The viewport afterwards.", false, false,
		[viewport, &gameGui, describeView, setChecked](const JSONValue& arguments) -> ApiResult {
			const bool hasCanvasWidth = !arguments["canvasWidth"].isType(base::JSONType::None);
			const bool hasCanvasHeight = !arguments["canvasHeight"].isType(base::JSONType::None);
			const bool hasResolutionWidth = !arguments["resolutionWidth"].isType(base::JSONType::None);
			const bool hasResolutionHeight = !arguments["resolutionHeight"].isType(base::JSONType::None);
			if (hasCanvasWidth != hasCanvasHeight || hasResolutionWidth != hasResolutionHeight)
				return ApiResult::fail("A size needs both its width and its height.");

			const auto inRange = [](double value) -> bool { return value >= MIN_CANVAS_SIDE && value <= MAX_CANVAS_SIDE; };
			if (hasCanvasWidth && !(inRange(ApiHelpers::getNumber(arguments, "canvasWidth", 0.0)) && inRange(ApiHelpers::getNumber(arguments, "canvasHeight", 0.0))))
				return ApiResult::fail(std::format("A canvas side must be from {} to {}.", MIN_CANVAS_SIDE, MAX_CANVAS_SIDE));

			const auto applyFlag = [&](const char* name, const char* command) -> void {
				if (arguments[name].isType(base::JSONType::Boolean))
					setChecked(command, ApiHelpers::getBool(arguments, name, false));
			};

			// Resolution first: a canvas change with Match Resolution on picks one by itself.
			if (hasResolutionWidth)
				viewport->setResolution(static_cast<int>(ApiHelpers::getNumber(arguments, "resolutionWidth", 0.0)), static_cast<int>(ApiHelpers::getNumber(arguments, "resolutionHeight", 0.0)));

			applyFlag("matchResolution", "view.matchResolution");
			if (hasCanvasWidth)
				viewport->setCanvasSize(static_cast<int>(ApiHelpers::getNumber(arguments, "canvasWidth", 0.0)), static_cast<int>(ApiHelpers::getNumber(arguments, "canvasHeight", 0.0)));

			// The GUI reloads on another thread; the picture of the viewport below is only right once it is done.
			QDeadlineTimer deadline(GUI_RELOAD_TIMEOUT_MILLISECONDS);
			while (gameGui.isBusy() && !deadline.hasExpired())
				QCoreApplication::processEvents(QEventLoop::AllEvents, 20);

			applyFlag("showGrid", "view.showGrid");
			applyFlag("snapToGrid", "view.snapToGrid");
			applyFlag("showSnapGrid", "view.showSnapGrid");
			applyFlag("livePreview", "view.livePreview");
			applyFlag("testMode", "view.testMode");

			const std::string zoom = ApiHelpers::getString(arguments, "zoom");
			if (zoom == "in") viewport->zoomIn();
			else if (zoom == "out") viewport->zoomOut();
			else if (zoom == "reset") viewport->resetZoom();
			else if (zoom == "fit") viewport->fit();

			if (ApiHelpers::getBool(arguments, "resetPan", false))
				viewport->resetPan();

			return ApiResult::ok(describeView());
		});

	ApiHelpers::add(api, "view.screenshot", "A picture of the editor. `canvas` is the game GUI as it is drawn, at the size of the canvas, without the editor around it; `window` is the whole editor window.",
		{ ApiHelpers::param("target", "string", "What to capture; the canvas when left out. `all` is every window of the editor that is open (settings, toasts, dialogs) on one picture.", false, { "canvas", "window", "all" }),
		  ApiHelpers::param("maxWidth", "integer", "Scale the picture down to this width; 1280 when left out, 0 keeps the full size.", false),
		  ApiHelpers::param("path", "string", "Also save the PNG here.", false) },
		"{ width: integer, height: integer }", "The size of the picture; the picture itself comes along.", true, false,
		[this, &gameGui](const JSONValue& arguments) -> ApiResult {
			QImage image;
			const std::string target = ApiHelpers::getString(arguments, "target", "canvas");
			if (target == "window") {
				image = captureWindow(reinterpret_cast<HWND>(this->winId()));
			} else if (target == "all") {
				image = captureAllWindows();
			} else {
				std::vector<uint8_t> pixels;
				uint32_t width = 0;
				uint32_t height = 0;
				if (!gameGui.captureCanvas(pixels, width, height))
					return ApiResult::fail("The canvas could not be read.");

				image = QImage(pixels.data(), static_cast<int>(width), static_cast<int>(height), static_cast<int>(width * 4), QImage::Format_RGBA8888).copy();
			}

			if (image.isNull())
				return ApiResult::fail("The picture could not be taken.");

			const int maxWidth = static_cast<int>(ApiHelpers::getNumber(arguments, "maxWidth", DEFAULT_SCREENSHOT_WIDTH));
			if (maxWidth > 0 && image.width() > maxWidth)
				image = image.scaledToWidth(maxWidth, Qt::SmoothTransformation);

			scripting::ApiResult result = ApiResult::ok(sizeToJson(image.width(), image.height()));
			result.images.push_back({ "image/png", encodePng(image) });

			const std::string path = ApiHelpers::getString(arguments, "path");
			if (!path.empty()) {
				if (platform::FileSystem::isGameDirectory(path))
					return ApiResult::fail("The game's own files are read-only. Choose another place.");

				const std::string& png = result.images.front().data;
				if (!this->deps_.fileSystem.writeFile(path, png.data(), png.size()))
					return ApiResult::fail(std::format("'{}' could not be written.", path));
			}

			return result;
		});

	// The GUI's input is the same one the Test Mode window feeds, so these work the GUI like a player would. Positions are canvas pixels.
	const auto pointParams = []() -> std::vector<scripting::ApiParam> {
		return { ApiHelpers::param("x", "integer", "X in canvas pixels, from the left."), ApiHelpers::param("y", "integer", "Y in canvas pixels, from the top.") };
	};

	ApiHelpers::add(api, "input.move", "Moves the mouse over the GUI, for hover effects.", pointParams(), "", "", false, false,
		[&gameGui](const JSONValue& arguments) -> ApiResult {
			gameGui.injectMouseMove(static_cast<int>(ApiHelpers::getNumber(arguments, "x", 0.0)), static_cast<int>(ApiHelpers::getNumber(arguments, "y", 0.0)));
			return ApiResult::ok();
		});

	std::vector<scripting::ApiParam> clickParams = pointParams();
	clickParams.push_back(ApiHelpers::param("button", "string", "The mouse button; left when left out.", false, { "left", "right", "middle" }));
	clickParams.push_back(ApiHelpers::param("shift", "boolean", "Hold Shift (shift-click on a container slot moves its items).", false));
	clickParams.push_back(ApiHelpers::param("control", "boolean", "Hold Control.", false));
	ApiHelpers::add(api, "input.click", "Presses and releases a mouse button on the GUI, like a click in Test Mode.", clickParams, "", "", false, false,
		[&gameGui](const JSONValue& arguments) -> ApiResult {
			const int x = static_cast<int>(ApiHelpers::getNumber(arguments, "x", 0.0));
			const int y = static_cast<int>(ApiHelpers::getNumber(arguments, "y", 0.0));
			const std::string name = ApiHelpers::getString(arguments, "button", "left");
			const gamegui::PointerButton button = name == "right" ? gamegui::PointerButton::Right : name == "middle" ? gamegui::PointerButton::Middle : gamegui::PointerButton::Left;

			gameGui.injectModifiers(ApiHelpers::getBool(arguments, "shift", false), ApiHelpers::getBool(arguments, "control", false));
			gameGui.injectMouseMove(x, y);
			gameGui.injectMouseButton(x, y, button, true);
			gameGui.injectMouseButton(x, y, button, false);
			gameGui.injectModifiers(false, false);
			return ApiResult::ok();
		});

	std::vector<scripting::ApiParam> dragParams = pointParams();
	dragParams.push_back(ApiHelpers::param("toX", "integer", "Where to release, X in canvas pixels."));
	dragParams.push_back(ApiHelpers::param("toY", "integer", "Where to release, Y in canvas pixels."));
	dragParams.push_back(ApiHelpers::param("button", "string", "The mouse button; left when left out.", false, { "left", "right", "middle" }));
	ApiHelpers::add(api, "input.drag", "Presses a mouse button at one point, moves to another and releases: drags a slider or an item.", dragParams, "", "", false, false,
		[&gameGui](const JSONValue& arguments) -> ApiResult {
			const int x = static_cast<int>(ApiHelpers::getNumber(arguments, "x", 0.0));
			const int y = static_cast<int>(ApiHelpers::getNumber(arguments, "y", 0.0));
			const int toX = static_cast<int>(ApiHelpers::getNumber(arguments, "toX", 0.0));
			const int toY = static_cast<int>(ApiHelpers::getNumber(arguments, "toY", 0.0));
			const std::string name = ApiHelpers::getString(arguments, "button", "left");
			const gamegui::PointerButton button = name == "right" ? gamegui::PointerButton::Right : name == "middle" ? gamegui::PointerButton::Middle : gamegui::PointerButton::Left;

			gameGui.injectMouseMove(x, y);
			gameGui.injectMouseButton(x, y, button, true);

			constexpr int STEPS = 8;
			for (int step = 1; step <= STEPS; ++step)
				gameGui.injectMouseMove(x + (toX - x) * step / STEPS, y + (toY - y) * step / STEPS);

			gameGui.injectMouseButton(toX, toY, button, false);
			return ApiResult::ok();
		});

	std::vector<scripting::ApiParam> wheelParams = pointParams();
	wheelParams.push_back(ApiHelpers::param("delta", "integer", "Notches times 120; positive scrolls up."));
	ApiHelpers::add(api, "input.wheel", "Turns the mouse wheel over the GUI.", wheelParams, "", "", false, false,
		[&gameGui](const JSONValue& arguments) -> ApiResult {
			gameGui.injectMouseWheel(static_cast<int>(ApiHelpers::getNumber(arguments, "x", 0.0)), static_cast<int>(ApiHelpers::getNumber(arguments, "y", 0.0)), static_cast<int>(ApiHelpers::getNumber(arguments, "delta", 0.0)));
			return ApiResult::ok();
		});

	ApiHelpers::add(api, "input.type", "Types text into the GUI's focused edit box.", { ApiHelpers::param("text", "string", "The text.") }, "", "", false, false,
		[&gameGui](const JSONValue& arguments) -> ApiResult {
			const std::string text = ApiHelpers::getString(arguments, "text");
			const QString characters = QString::fromStdString(text);
			for (const char32_t code : characters.toUcs4()) {
				gameGui.injectKeyPress(0, static_cast<uint32_t>(code));
				gameGui.injectKeyRelease(0);
			}

			return ApiResult::ok();
		});

	std::vector<std::string> keyList;
	for (const NamedKey& key : NAMED_KEYS)
		keyList.push_back(key.name);

	ApiHelpers::add(api, "input.key", "Presses and releases a key in the GUI.", { ApiHelpers::param("key", "string", "The key.", true, keyList) }, "", "", false, false,
		[&gameGui](const JSONValue& arguments) -> ApiResult {
			const std::string name = ApiHelpers::getString(arguments, "key");
			for (const NamedKey& key : NAMED_KEYS) {
				if (name == key.name) {
					gameGui.injectKeyPress(key.scanCode, 0);
					gameGui.injectKeyRelease(key.scanCode);
					return ApiResult::ok();
				}
			}

			return ApiResult::fail(std::format("There is no key '{}'.", name));
		});

	registerUiApi(api, *this);

	ApiHelpers::add(api, "templates.list", "The layouts to start from: the editor's own, and the ones the addons that are on bring in `ReGui/Templates` of their mod.",
		{}, "table[]", "Each with name, description, source and path.", true, false,
		[this](const JSONValue&) -> ApiResult {
			JSONArray templates;
			for (const editor::LayoutTemplate& layoutTemplate : this->collectTemplates()) {
				JSONObject entry;
				entry["name"] = JSONValue(layoutTemplate.name);
				entry["description"] = JSONValue(layoutTemplate.description);
				entry["source"] = JSONValue(layoutTemplate.source);
				entry["path"] = JSONValue(layoutTemplate.path.generic_string());
				templates.push_back(JSONValue(std::move(entry)));
			}

			return ApiResult::ok(JSONValue(std::move(templates)));
		});

	ApiHelpers::add(api, "templates.create", "Starts a new layout from a template. The layout has no file; saving asks where to put it.",
		{ ApiHelpers::param("path", "string", "The path of the template, from `templates.list`."),
		  ApiHelpers::param("discard", "boolean", "Throw away unsaved changes of the layout that is open. Without it an unsaved layout makes this fail.", false) },
		"", "", false, true,
		[this](const JSONValue& arguments) -> ApiResult {
			if (this->deps_.document.isDirty() && !ApiHelpers::getBool(arguments, "discard", false))
				return ApiResult::fail("The open layout has unsaved changes. Save it first, or pass discard = true to throw them away.");

			const std::string path = ApiHelpers::getString(arguments, "path");
			bool isTemplate = false;
			for (const editor::LayoutTemplate& layoutTemplate : this->collectTemplates())
				isTemplate = isTemplate || layoutTemplate.path.generic_string() == path;

			if (!isTemplate)
				return ApiResult::fail("That is not a template. `templates.list` shows them.");

			if (!this->deps_.document.newFromTemplate(path))
				return ApiResult::fail("The template could not be loaded. The Output has the reason.");

			return ApiResult::ok();
		});

	ApiHelpers::add(api, "settings.get", "The editor's settings, as they are in the settings window (the window layout and recent files are left out).", {}, "table", "", true, false,
		[&config](const JSONValue&) -> ApiResult {
			JSONValue values = config.get().serialize();
			if (JSONObject* object = values.get<JSONObject>()) {
				for (const char* hidden : { "windowGeometry", "windowState", "recentLayouts", "keybindings" })
					object->erase(hidden);
			}

			return ApiResult::ok(std::move(values));
		});

	ApiHelpers::add(api, "settings.set", "Changes settings, by the names settings.get shows. Keybindings and the window layout cannot be changed this way.",
		{ ApiHelpers::param("values", "object", "The settings to change, by name.") }, "table", "The settings afterwards.", false, false,
		[this, &config](const JSONValue& arguments) -> ApiResult {
			const JSONObject* values = arguments["values"].get<JSONObject>();
			if (!values)
				return ApiResult::fail("The values must be an object.");

			JSONValue current = config.get().serialize();
			JSONObject* merged = current.get<JSONObject>();
			if (!merged)
				return ApiResult::fail("The settings could not be read.");

			for (const auto& [name, value] : *values) {
				if (name == "windowGeometry" || name == "windowState" || name == "recentLayouts" || name == "keybindings" || !merged->contains(name))
					return ApiResult::fail(std::format("'{}' is not a setting that can be changed here.", name));

				(*merged)[name] = value;
			}

			platform::Configuration changed;
			if (!changed.deserialize(current))
				return ApiResult::fail(std::format("The value of '{}' does not fit that setting.", changed.getFailedKey()));

			// What this route cannot change stays as it is.
			const platform::Configuration& before = config.get();
			changed.windowGeometry = before.windowGeometry;
			changed.windowState = before.windowState;
			changed.recentLayouts = before.recentLayouts;
			changed.keybindings = before.keybindings;

			config.edit() = changed;
			(void)config.save();
			this->applySettings();

			JSONValue shown = config.get().serialize();
			if (JSONObject* object = shown.get<JSONObject>()) {
				for (const char* hidden : { "windowGeometry", "windowState", "recentLayouts", "keybindings" })
					object->erase(hidden);
			}

			return ApiResult::ok(std::move(shown));
		});
}
