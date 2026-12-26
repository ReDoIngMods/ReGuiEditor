#include "UiApi.hpp"

#include <Base/Automation/Automation.hpp>
#include <Base/Json/JSONValue.hpp>

#include <Editor/Api/ApiHelpers.hpp>

#include <Scripting/Api/ApiRegistry.hpp>

#include <QtCore/QEvent>
#include <QtCore/QObject>
#include <QtCore/QPoint>
#include <QtCore/QPointer>
#include <QtCore/QRect>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QAbstractSpinBox>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QWidget>

#include <algorithm>
#include <format>
#include <string>
#include <vector>

using base::JSONArray;
using base::JSONObject;
using base::JSONValue;
using editor::ApiHelpers;
using scripting::ApiResult;

constexpr int MAX_ITEMS_PER_VIEW = 200;

// One thing in a window that can be clicked or typed into.
struct Target {
	std::string kind;
	std::string name; // The object name
	std::string text;
	std::string label; // What names it when its own text does not: the title of its row in a settings page
	bool enabled = true;
	int checked = -1; // -1 = not checkable
	QRect rect;       // On the screen, in Qt's coordinates
};

[[nodiscard]] static std::string toText(QString text) {
	text.remove('&');
	return text.toStdString();
}

// The words of a list row that was built from widgets.
[[nodiscard]] static std::string rowText(QAbstractItemView& view, const QModelIndex& index) {
	const QString display = index.data(Qt::DisplayRole).toString();
	if (!display.isEmpty())
		return toText(display);

	QString joined;
	if (QWidget* widget = view.indexWidget(index)) {
		for (const QLabel* label : widget->findChildren<QLabel*>()) {
			if (label->text().isEmpty())
				continue;

			joined += joined.isEmpty() ? label->text() : " | " + label->text();
		}
	}

	return toText(joined);
}

static void addItems(QAbstractItemView& view, const QModelIndex& parent, int& budget, std::vector<Target>& targets) {
	QAbstractItemModel* model = view.model();
	if (!model)
		return;

	const QTreeView* tree = qobject_cast<QTreeView*>(&view);
	for (int row = 0; row < model->rowCount(parent) && budget > 0; ++row) {
		const QModelIndex index = model->index(row, 0, parent);
		const QRect visible = view.visualRect(index).intersected(view.viewport()->rect());
		if (!visible.isEmpty()) {
			Target target;
			target.kind = "item";
			target.name = view.objectName().toStdString();
			target.text = rowText(view, index);
			target.enabled = index.flags().testFlag(Qt::ItemIsEnabled);
			target.rect = QRect(view.viewport()->mapToGlobal(visible.topLeft()), visible.size());
			targets.push_back(std::move(target));
			--budget;
		}

		if (tree && tree->isExpanded(index))
			addItems(view, index, budget, targets);
	}
}

[[nodiscard]] static bool isControl(const QWidget* widget) {
	if (qobject_cast<const QAbstractButton*>(widget) || qobject_cast<const QComboBox*>(widget) || qobject_cast<const QAbstractSpinBox*>(widget))
		return true;

	// The edit inside a spin box or a combo box is part of it.
	return qobject_cast<const QLineEdit*>(widget) && !qobject_cast<const QAbstractSpinBox*>(widget->parentWidget()) && !qobject_cast<const QComboBox*>(widget->parentWidget());
}

// The first label next to a control, when the control is the only one in its row.
[[nodiscard]] static std::string labelOf(const QWidget* control) {
	const QWidget* row = control->parentWidget();
	if (!row)
		return {};

	int controls = 0;
	for (const QWidget* widget : row->findChildren<QWidget*>()) {
		if (widget->isVisible() && isControl(widget))
			++controls;
	}

	if (controls != 1)
		return {};

	for (const QLabel* label : row->findChildren<QLabel*>()) {
		if (!label->text().isEmpty() && label->isVisible())
			return toText(label->text());
	}

	return {};
}

// Everything in a window that a user can click or type into, as it is on the screen.
static void collect(QWidget& window, std::vector<Target>& targets) {
	const auto globalRect = [](const QWidget* widget) -> QRect { return QRect(widget->mapToGlobal(QPoint(0, 0)), widget->size()); };

	if (const QMenu* menu = qobject_cast<QMenu*>(&window)) {
		for (QAction* action : menu->actions()) {
			if (action->isSeparator() || !action->isVisible())
				continue;

			Target target;
			target.kind = "menuitem";
			target.text = toText(action->text());
			target.enabled = action->isEnabled();
			target.checked = action->isCheckable() ? (action->isChecked() ? 1 : 0) : -1;
			target.rect = QRect(menu->mapToGlobal(menu->actionGeometry(action).topLeft()), menu->actionGeometry(action).size());
			targets.push_back(std::move(target));
		}
		return;
	}

	for (QWidget* widget : window.findChildren<QWidget*>()) {
		// A dialog is a child of its window in Qt's tree, but it is a window of its own.
		if (!widget->isVisible() || widget->window() != &window)
			continue;

		Target target;
		target.name = widget->objectName().toStdString();
		target.enabled = widget->isEnabled();
		target.rect = globalRect(widget);

		if (const QAbstractButton* button = qobject_cast<QAbstractButton*>(widget)) {
			target.kind = qobject_cast<const QCheckBox*>(button) ? "checkbox" : qobject_cast<const QRadioButton*>(button) ? "radio" : qobject_cast<const QToolButton*>(button) ? "toolbutton" : "button";
			target.text = toText(button->text());
			target.checked = button->isCheckable() ? (button->isChecked() ? 1 : 0) : -1;
		} else if (const QComboBox* combo = qobject_cast<QComboBox*>(widget)) {
			target.kind = "combo";
			target.text = toText(combo->currentText());
		} else if (const QAbstractSpinBox* spin = qobject_cast<QAbstractSpinBox*>(widget)) {
			target.kind = "spinbox";
			target.text = toText(spin->text());
		} else if (const QLineEdit* edit = qobject_cast<QLineEdit*>(widget)) {
			// The edit inside a spin box or a combo box is part of it.
			if (qobject_cast<QAbstractSpinBox*>(widget->parentWidget()) || qobject_cast<QComboBox*>(widget->parentWidget()))
				continue;

			target.kind = "edit";
			target.text = edit->text().toStdString();
		} else if (const QTabBar* tabs = qobject_cast<QTabBar*>(widget)) {
			for (int index = 0; index < tabs->count(); ++index) {
				Target tab;
				tab.kind = "tab";
				tab.name = target.name;
				tab.text = toText(tabs->tabText(index));
				tab.enabled = tabs->isTabEnabled(index);
				tab.checked = tabs->currentIndex() == index ? 1 : 0;
				tab.rect = QRect(tabs->mapToGlobal(tabs->tabRect(index).topLeft()), tabs->tabRect(index).size());
				targets.push_back(std::move(tab));
			}
			continue;
		} else if (QMenuBar* bar = qobject_cast<QMenuBar*>(widget)) {
			for (QAction* action : bar->actions()) {
				Target entry;
				entry.kind = "menu";
				entry.text = toText(action->text());
				entry.enabled = action->isEnabled();
				entry.rect = QRect(bar->mapToGlobal(bar->actionGeometry(action).topLeft()), bar->actionGeometry(action).size());
				targets.push_back(std::move(entry));
			}
			continue;
		} else if (QAbstractItemView* view = qobject_cast<QAbstractItemView*>(widget)) {
			int budget = MAX_ITEMS_PER_VIEW;
			addItems(*view, QModelIndex(), budget, targets);
			continue;
		} else {
			continue;
		}

		if (isControl(widget))
			target.label = labelOf(widget);

		targets.push_back(std::move(target));
	}
}

// The window an operation works on: the one named, else the open menu, the modal dialog, a dialog that is open (it may not be active yet) or the active window.
[[nodiscard]] static QWidget* findWindow(const std::string& needle, QWidget& mainWindow) {
	if (needle.empty()) {
		if (QWidget* popup = QApplication::activePopupWidget())
			return popup;

		if (QWidget* modal = QApplication::activeModalWidget())
			return modal;

		for (QWidget* window : QApplication::topLevelWidgets()) {
			if (window->isVisible() && window != &mainWindow && qobject_cast<QDialog*>(window) && window->width() > 1)
				return window;
		}

		QWidget* active = QApplication::activeWindow();
		return active ? active : &mainWindow;
	}

	const QString wanted = QString::fromStdString(needle);
	for (QWidget* window : QApplication::topLevelWidgets()) {
		if (window->isVisible() && (window->windowTitle().contains(wanted, Qt::CaseInsensitive) || window->objectName().compare(wanted, Qt::CaseInsensitive) == 0))
			return window;
	}

	return nullptr;
}

[[nodiscard]] static bool hasNumber(const JSONValue& arguments, const char* name) {
	double number = 0.0;
	return arguments[name].get(number);
}

[[nodiscard]] static JSONValue rectToJson(const QRect& rect) {
	JSONObject object;
	object["x"] = JSONValue(rect.x());
	object["y"] = JSONValue(rect.y());
	object["width"] = JSONValue(rect.width());
	object["height"] = JSONValue(rect.height());
	return JSONValue(std::move(object));
}

[[nodiscard]] static JSONValue targetToJson(const Target& target) {
	JSONObject object;
	object["kind"] = JSONValue(target.kind);
	if (!target.name.empty())
		object["name"] = JSONValue(target.name);

	object["text"] = JSONValue(target.text);
	if (!target.label.empty())
		object["label"] = JSONValue(target.label);

	object["enabled"] = JSONValue(target.enabled);
	if (target.checked >= 0)
		object["checked"] = JSONValue(target.checked == 1);

	object["rect"] = rectToJson(target.rect);
	return JSONValue(std::move(object));
}

[[nodiscard]] static bool isSameText(const std::string& text, const std::string& wanted, bool exact) {
	const QString left = QString::fromStdString(text);
	const QString right = QString::fromStdString(wanted);
	return exact ? left.compare(right, Qt::CaseInsensitive) == 0 : left.contains(right, Qt::CaseInsensitive);
}

// The window a click went to. A window that opened without taking the focus is not the active one, but the keys that follow belong to it.
static QPointer<QWidget> lastWindow;

// Windows that open while the editor is worked by a program do not take the focus from the user. The attribute has to be set before the window is shown.
class NoFocusStealing final : public QObject {
public:
	using QObject::QObject;

	bool eventFilter(QObject* watched, QEvent* event) override {
		if (event->type() == QEvent::Polish && watched->isWidgetType() && base::Automation::isActive()) {
			QWidget* widget = static_cast<QWidget*>(watched);
			if (widget->isWindow())
				widget->setAttribute(Qt::WA_ShowWithoutActivating);
		}

		return false;
	}
};

// The widget of `window` at a point of the screen. It is looked for in the editor's own widgets, not on the desktop: another program's window in front does not matter.
[[nodiscard]] static QWidget* widgetIn(QWidget* window, const QPoint& global) {
	if (!window || !window->isVisible() || !window->frameGeometry().contains(global))
		return nullptr;

	QWidget* child = window->childAt(window->mapFromGlobal(global));
	return child ? child : window;
}

// The window at a point: the open menu, the modal dialog, then any other.
[[nodiscard]] static QWidget* windowAt(const QPoint& global) {
	for (QWidget* window : { QApplication::activePopupWidget(), QApplication::activeModalWidget() }) {
		if (widgetIn(window, global))
			return window;
	}

	for (QWidget* window : QApplication::topLevelWidgets()) {
		if (window->width() > 1 && widgetIn(window, global))
			return window;
	}

	return nullptr;
}

static void sendMouse(QWidget* window, const QPoint& global, QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons buttons) {
	// The widget is looked for again each time: a click can close the window it was in.
	QWidget* receiver = widgetIn(window, global);
	if (!receiver)
		return;

	lastWindow = receiver->window();

	const QPointF local = receiver->mapFromGlobal(global);
	QMouseEvent event(type, local, local, QPointF(global), button, buttons, Qt::NoModifier);
	QApplication::sendEvent(receiver, &event);
}

// A drag keeps going to the widget it started on, like a real mouse grab, even when the mouse leaves it.
static void sendMouseTo(QWidget* receiver, const QPoint& global, QEvent::Type type, Qt::MouseButton button, Qt::MouseButtons buttons) {
	const QPointF local = receiver->mapFromGlobal(global);
	QMouseEvent event(type, local, local, QPointF(global), button, buttons, Qt::NoModifier);
	QApplication::sendEvent(receiver, &event);
}

struct NamedQtKey {
	const char* name;
	Qt::Key key;
};

constexpr NamedQtKey QT_KEYS[] = {
	{ "enter", Qt::Key_Return }, { "escape", Qt::Key_Escape }, { "tab", Qt::Key_Tab }, { "backtab", Qt::Key_Backtab }, { "backspace", Qt::Key_Backspace },
	{ "delete", Qt::Key_Delete }, { "insert", Qt::Key_Insert }, { "space", Qt::Key_Space }, { "up", Qt::Key_Up }, { "down", Qt::Key_Down }, { "left", Qt::Key_Left },
	{ "right", Qt::Key_Right }, { "home", Qt::Key_Home }, { "end", Qt::Key_End }, { "pageup", Qt::Key_PageUp }, { "pagedown", Qt::Key_PageDown },
	{ "f1", Qt::Key_F1 }, { "f2", Qt::Key_F2 }, { "f3", Qt::Key_F3 }, { "f4", Qt::Key_F4 }, { "f5", Qt::Key_F5 }, { "f6", Qt::Key_F6 },
	{ "f7", Qt::Key_F7 }, { "f8", Qt::Key_F8 }, { "f9", Qt::Key_F9 }, { "f10", Qt::Key_F10 }, { "f11", Qt::Key_F11 }, { "f12", Qt::Key_F12 }
};

// The widget that gets the keys: the one with the focus in the window that was clicked last, else the one with the focus, else the window that is active.
[[nodiscard]] static QWidget* keyReceiver() {
	// The window that was clicked last, if it is still there and is not the active one.
	if (lastWindow && lastWindow->isVisible() && lastWindow != QApplication::activeWindow() && !QApplication::activePopupWidget()) {
		QWidget* focus = lastWindow->focusWidget();
		return focus ? focus : lastWindow.data();
	}

	if (QWidget* focus = QApplication::focusWidget())
		return focus;

	return QApplication::activeWindow();
}

static void sendKey(Qt::Key key, Qt::KeyboardModifiers modifiers, const QString& text) {
	QWidget* receiver = keyReceiver();
	if (!receiver)
		return;

	QKeyEvent press(QEvent::KeyPress, key, modifiers, text);
	QApplication::sendEvent(receiver, &press);

	// The press may have closed the window.
	receiver = keyReceiver();
	if (!receiver)
		return;

	QKeyEvent release(QEvent::KeyRelease, key, modifiers, text);
	QApplication::sendEvent(receiver, &release);
}

void ui::registerUiApi(scripting::ApiRegistry& api, QWidget& mainWindow) {
	qApp->installEventFilter(new NoFocusStealing(qApp));

	const auto windowParam = []() -> scripting::ApiParam {
		return ApiHelpers::param("window", "string", "Part of the title (or the object name) of the window; the open menu, the dialog that is open or the main window when left out.", false);
	};

	ApiHelpers::add(api, "ui.windows", "The windows of the editor that are on the screen: the main window, dialogs, menus. Unlike `input.*` these are the editor's own windows, not the game GUI.",
		{}, "table[]", "Each with title, name, class, active, modal and rect.", true, false,
		[](const JSONValue&) -> ApiResult {
			JSONArray windows;
			const QWidget* active = QApplication::activeWindow();
			for (QWidget* window : QApplication::topLevelWidgets()) {
				if (!window->isVisible() || window->width() <= 1 || window->height() <= 1)
					continue;

				JSONObject entry;
				entry["title"] = JSONValue(window->windowTitle().toStdString());
				entry["name"] = JSONValue(window->objectName().toStdString());
				entry["class"] = JSONValue(std::string(window->metaObject()->className()));
				entry["active"] = JSONValue(window == active);
				entry["modal"] = JSONValue(window->isModal());
				entry["rect"] = rectToJson(window->frameGeometry());
				windows.push_back(JSONValue(std::move(entry)));
			}

			return ApiResult::ok(JSONValue(std::move(windows)));
		});

	ApiHelpers::add(api, "ui.widgets", "What can be clicked or typed into in a window: buttons, check boxes, edits, combo boxes, tabs, menus and the visible rows of lists and trees. Use the text or the name it shows with `ui.click`.",
		{ windowParam() }, "table[]", "Each with kind, name, text, label (the title of its row, for a control without a text of its own), enabled, checked (when it can be) and the rect on the screen.", true, false,
		[&mainWindow](const JSONValue& arguments) -> ApiResult {
			QWidget* window = findWindow(ApiHelpers::getString(arguments, "window"), mainWindow);
			if (!window)
				return ApiResult::fail("There is no window like that on the screen. `ui.windows` lists them.");

			std::vector<Target> targets;
			collect(*window, targets);

			JSONArray widgets;
			for (const Target& target : targets)
				widgets.push_back(targetToJson(target));

			return ApiResult::ok(JSONValue(std::move(widgets)));
		});

	ApiHelpers::add(api, "ui.click", "Clicks something in one of the editor's windows by sending the mouse events inside the program. The real mouse is not moved. Name what to click by its text, its label or its object name (see `ui.widgets`), or give a point of the screen.",
		{ windowParam(),
		  ApiHelpers::param("text", "string", "The text or the label of what to click. A part of it is enough when only one thing has it; with `exact` it has to be all of it.", false),
		  ApiHelpers::param("name", "string", "The object name of what to click.", false),
		  ApiHelpers::param("kind", "string", "Only things of this kind: button, checkbox, radio, toolbutton, edit, combo, spinbox, tab, menu, menuitem or item.", false),
		  ApiHelpers::param("index", "integer", "Which one, counted from 0, when several match; the first when left out.", false),
		  ApiHelpers::param("exact", "boolean", "The text has to match all of it, not a part. False when left out.", false),
		  ApiHelpers::param("x", "integer", "Instead of a target: X on the screen, in the units of `rect`.", false),
		  ApiHelpers::param("y", "integer", "Instead of a target: Y on the screen, in the units of `rect`.", false),
		  ApiHelpers::param("button", "string", "The mouse button; left when left out.", false, { "left", "right", "middle" }),
		  ApiHelpers::param("double", "boolean", "Click twice quickly, which opens a row of a list. False when left out.", false) },
		"table", "What was clicked: its kind, text and the point.", false, false,
		[&mainWindow](const JSONValue& arguments) -> ApiResult {
			QPoint point;
			QPointer<QWidget> targetWindow;
			std::string description = "the point";

			const bool hasPoint = hasNumber(arguments, "x") && hasNumber(arguments, "y");
			if (hasPoint) {
				point = QPoint(static_cast<int>(ApiHelpers::getNumber(arguments, "x", 0.0)), static_cast<int>(ApiHelpers::getNumber(arguments, "y", 0.0)));
				targetWindow = windowAt(point);
			} else {
				QWidget* window = findWindow(ApiHelpers::getString(arguments, "window"), mainWindow);
				if (!window)
					return ApiResult::fail("There is no window like that on the screen. `ui.windows` lists them.");

				const std::string text = ApiHelpers::getString(arguments, "text");
				const std::string name = ApiHelpers::getString(arguments, "name");
				const std::string kind = ApiHelpers::getString(arguments, "kind");
				if (text.empty() && name.empty())
					return ApiResult::fail("Give the text or the name of what to click, or a point (x and y).");

				std::vector<Target> targets;
				collect(*window, targets);

				const bool exact = ApiHelpers::getBool(arguments, "exact", false);
				std::vector<const Target*> matches;
				for (const Target& target : targets) {
					if (!name.empty() && target.name != name)
						continue;
					if (!text.empty() && !isSameText(target.text, text, exact) && !isSameText(target.label, text, exact))
						continue;
					if (!kind.empty() && target.kind != kind)
						continue;

					matches.push_back(&target);
				}

				// A text that is all of one thing wins over the ones that only contain it.
				if (matches.size() > 1 && !text.empty() && !exact) {
					std::vector<const Target*> whole;
					for (const Target* match : matches) {
						if (isSameText(match->text, text, true) || isSameText(match->label, text, true))
							whole.push_back(match);
					}

					if (!whole.empty())
						matches = whole;
				}

				if (matches.empty())
					return ApiResult::fail("Nothing in that window matches. `ui.widgets` lists what there is.");

				const int index = static_cast<int>(ApiHelpers::getNumber(arguments, "index", 0.0));
				if (index < 0 || index >= static_cast<int>(matches.size()))
					return ApiResult::fail(std::format("There are {} matches, so the index has to be from 0 to {}.", matches.size(), matches.size() - 1));

				if (matches.size() > 1 && !hasNumber(arguments, "index"))
					return ApiResult::fail(std::format("{} things match; give the index (0 to {}), or more of the text.", matches.size(), matches.size() - 1));

				const Target& target = *matches[static_cast<size_t>(index)];
				if (!target.enabled)
					return ApiResult::fail(std::format("'{}' is disabled.", target.text));

				point = target.rect.center();
				targetWindow = window;
				description = std::format("{} '{}'", target.kind, target.text);
			}

			const std::string buttonName = ApiHelpers::getString(arguments, "button", "left");
			const Qt::MouseButton button = buttonName == "right" ? Qt::RightButton : buttonName == "middle" ? Qt::MiddleButton : Qt::LeftButton;
			const bool isDouble = ApiHelpers::getBool(arguments, "double", false);

			if (!widgetIn(targetWindow, point))
				return ApiResult::fail(std::format("Nothing of the editor is at ({}, {}).", point.x(), point.y()));

			// Later, from the event loop: a click can open a dialog that runs its own loop, and this must return first.
			QTimer::singleShot(0, qApp, [targetWindow, point, button, isDouble]() -> void {
				base::Automation::mark();

				QWidget* window = targetWindow.data();
				sendMouse(window, point, QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
				sendMouse(window, point, QEvent::MouseButtonPress, button, button);
				sendMouse(window, point, QEvent::MouseButtonRelease, button, Qt::NoButton);
				if (isDouble) {
					sendMouse(window, point, QEvent::MouseButtonDblClick, button, button);
					sendMouse(window, point, QEvent::MouseButtonRelease, button, Qt::NoButton);
				}
			});

			JSONObject result;
			result["clicked"] = JSONValue(description);
			result["x"] = JSONValue(point.x());
			result["y"] = JSONValue(point.y());
			return ApiResult::ok(JSONValue(std::move(result)));
		});

	ApiHelpers::add(api, "ui.drag", "Presses a mouse button at one point of the editor, moves to another and releases, by sending the mouse events inside the program, so the real mouse is not moved. This is what moves and resizes a selected widget in the viewport, or drags a splitter. Points are on the screen, in the units of `rect` of `ui.windows`.",
		{ ApiHelpers::param("x", "integer", "Where the drag starts: X on the screen.", true),
		  ApiHelpers::param("y", "integer", "Where the drag starts: Y on the screen.", true),
		  ApiHelpers::param("toX", "integer", "Where the drag ends: X on the screen.", true),
		  ApiHelpers::param("toY", "integer", "Where the drag ends: Y on the screen.", true),
		  ApiHelpers::param("steps", "integer", "How many moves the mouse makes on the way, 1 to 200; 10 when left out.", false),
		  ApiHelpers::param("button", "string", "The mouse button; left when left out.", false, { "left", "right", "middle" }) },
		"table", "The start and end points.", false, false,
		[](const JSONValue& arguments) -> ApiResult {
			const QPoint from(static_cast<int>(ApiHelpers::getNumber(arguments, "x", 0.0)), static_cast<int>(ApiHelpers::getNumber(arguments, "y", 0.0)));
			const QPoint to(static_cast<int>(ApiHelpers::getNumber(arguments, "toX", 0.0)), static_cast<int>(ApiHelpers::getNumber(arguments, "toY", 0.0)));
			const int steps = std::clamp(static_cast<int>(ApiHelpers::getNumber(arguments, "steps", 10.0)), 1, 200);

			const std::string buttonName = ApiHelpers::getString(arguments, "button", "left");
			const Qt::MouseButton button = buttonName == "right" ? Qt::RightButton : buttonName == "middle" ? Qt::MiddleButton : Qt::LeftButton;

			QPointer<QWidget> window = windowAt(from);
			QPointer<QWidget> receiver = widgetIn(window, from);
			if (!receiver)
				return ApiResult::fail(std::format("Nothing of the editor is at ({}, {}).", from.x(), from.y()));

			lastWindow = receiver->window();

			QTimer::singleShot(0, qApp, [receiver, from, to, steps, button]() -> void {
				base::Automation::mark();

				if (!receiver)
					return;

				sendMouseTo(receiver, from, QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
				sendMouseTo(receiver, from, QEvent::MouseButtonPress, button, button);
				for (int step = 1; step <= steps && receiver; ++step)
					sendMouseTo(receiver, from + (to - from) * step / steps, QEvent::MouseMove, Qt::NoButton, button);

				if (receiver)
					sendMouseTo(receiver, to, QEvent::MouseButtonRelease, button, Qt::NoButton);
			});

			JSONObject result;
			result["x"] = JSONValue(from.x());
			result["y"] = JSONValue(from.y());
			result["toX"] = JSONValue(to.x());
			result["toY"] = JSONValue(to.y());
			return ApiResult::ok(JSONValue(std::move(result)));
		});

	std::vector<std::string> keyNames;
	for (const NamedQtKey& key : QT_KEYS)
		keyNames.push_back(key.name);

	ApiHelpers::add(api, "ui.key", "Presses and releases a key in the editor's own windows. It goes to the widget that has the focus, so a click or Tab picks where it goes. Shortcuts are not triggered this way; run the command with `commands.execute`.",
		{ ApiHelpers::param("key", "string", "A key by name, or one letter or digit.", true, keyNames),
		  ApiHelpers::param("shift", "boolean", "Hold Shift.", false),
		  ApiHelpers::param("control", "boolean", "Hold Control.", false),
		  ApiHelpers::param("alt", "boolean", "Hold Alt.", false) },
		"", "", false, false,
		[](const JSONValue& arguments) -> ApiResult {
			const std::string name = ApiHelpers::getString(arguments, "key");

			Qt::Key key = Qt::Key_unknown;
			QString text;
			for (const NamedQtKey& named : QT_KEYS) {
				if (name == named.name)
					key = named.key;
			}

			if (key == Qt::Key_unknown && name.size() == 1) {
				const QChar character = QChar::fromLatin1(name[0]).toUpper();
				if (character.isLetterOrNumber()) {
					key = static_cast<Qt::Key>(character.unicode());
					text = QString(QChar::fromLatin1(name[0]));
				}
			}

			if (key == Qt::Key_unknown)
				return ApiResult::fail(std::format("There is no key '{}'.", name));

			if (key == Qt::Key_Space)
				text = " ";

			Qt::KeyboardModifiers modifiers;
			if (ApiHelpers::getBool(arguments, "shift", false)) modifiers |= Qt::ShiftModifier;
			if (ApiHelpers::getBool(arguments, "control", false)) modifiers |= Qt::ControlModifier;
			if (ApiHelpers::getBool(arguments, "alt", false)) modifiers |= Qt::AltModifier;

			if (!keyReceiver())
				return ApiResult::fail("No window of the editor is active.");

			QTimer::singleShot(0, qApp, [key, modifiers, text]() -> void { sendKey(key, modifiers, text); });
			return ApiResult::ok();
		});

	ApiHelpers::add(api, "ui.type", "Types text into the widget of the editor that has the focus, such as an edit box that `ui.click` clicked.",
		{ ApiHelpers::param("text", "string", "The text.") }, "", "", false, false,
		[](const JSONValue& arguments) -> ApiResult {
			const QString text = QString::fromStdString(ApiHelpers::getString(arguments, "text"));
			if (!keyReceiver())
				return ApiResult::fail("No window of the editor is active.");

			QTimer::singleShot(0, qApp, [text]() -> void {
				for (const QChar character : text)
					sendKey(static_cast<Qt::Key>(character.toUpper().unicode()), Qt::NoModifier, QString(character));
			});
			return ApiResult::ok();
		});
}
