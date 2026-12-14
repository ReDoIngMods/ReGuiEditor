#include "InputRecorder.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Editor/Document/Document.hpp>

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QPointingDevice>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>

#include <algorithm>
#include <filesystem>
#include <format>

ui::InputRecorder::InputRecorder(QWidget& window, editor::Document& document) : QObject(&window), window_(window), document_(document) {
	QCoreApplication::instance()->installEventFilter(this);
}

const char* ui::InputRecorder::getTypeName(int type) {
	switch (type) {
	case QEvent::MouseButtonPress:
		return "press";
	case QEvent::MouseButtonRelease:
		return "release";
	case QEvent::MouseButtonDblClick:
		return "double";
	case QEvent::MouseMove:
		return "move";
	case QEvent::Wheel:
		return "wheel";
	case QEvent::KeyPress:
		return "keyPress";
	case QEvent::KeyRelease:
		return "keyRelease";
	default:
		return "";
	}
}

int ui::InputRecorder::getTypeFromName(const QString& name) {
	for (const int type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease, QEvent::MouseButtonDblClick, QEvent::MouseMove, QEvent::Wheel, QEvent::KeyPress, QEvent::KeyRelease }) {
		if (name == getTypeName(type))
			return type;
	}

	return 0;
}

bool ui::InputRecorder::isRecorded(int type) {
	return *getTypeName(type) != '\0';
}

std::string ui::InputRecorder::getDirectory() {
	return (QCoreApplication::applicationDirPath() + "/Recordings").toStdString();
}

QPoint ui::InputRecorder::getOrigin() const {
	return this->window_.mapToGlobal(QPoint(0, 0));
}

QWindow* ui::InputRecorder::getWindowAt(const QPoint& global) const {
	if (const QWidget* popup = QApplication::activePopupWidget())
		return popup->windowHandle();

	if (this->grabbed_)
		return this->grabbed_.data();

	if (QWindow* found = QGuiApplication::topLevelAt(global))
		return found;

	return this->window_.windowHandle();
}

bool ui::InputRecorder::start(std::string& error) {
	if (this->isReplaying_) {
		error = "A replay is running.";
		return false;
	}

	const QString directory = QString::fromStdString(getDirectory());
	if (!QDir().mkpath(directory)) {
		error = "The Recordings folder could not be made.";
		return false;
	}

	this->startLayout_ = (directory + "/session.start.relayout").toStdString();

	std::string exportError;
	if (this->document_.hasLayout() && !this->document_.exportLayout(this->startLayout_, "relayout", exportError)) {
		error = "The layout could not be kept: " + exportError;
		return false;
	}

	if (!this->document_.hasLayout())
		this->startLayout_.clear();

	this->events_.clear();
	this->lastMoveTime_ = -MOVE_INTERVAL_MILLISECONDS;
	this->clock_.start();
	this->isRecording_ = true;
	return true;
}

bool ui::InputRecorder::stop(std::string& path, std::string& error) {
	if (!this->isRecording_) {
		error = "Nothing is being recorded.";
		return false;
	}

	this->isRecording_ = false;

	// The layout the session started from goes with the recording.
	const QString directory = QString::fromStdString(getDirectory());
	const QString name = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
	const std::string recordingPath = (directory + "/input-" + name + ".rgrec").toStdString();
	std::string keptLayout;
	if (!this->startLayout_.empty()) {
		keptLayout = (directory + "/input-" + name + ".start.relayout").toStdString();
		QFile::remove(QString::fromStdString(keptLayout));
		if (!QFile::copy(QString::fromStdString(this->startLayout_), QString::fromStdString(keptLayout))) {
			error = "The layout the recording started from could not be kept.";
			return false;
		}
	}

	QJsonArray events;
	for (const Event& event : this->events_) {
		QJsonObject object;
		object["type"] = getTypeName(event.type);
		object["time"] = event.time;
		object["x"] = event.position.x();
		object["y"] = event.position.y();
		object["button"] = event.button;
		object["buttons"] = event.buttons;
		object["modifiers"] = event.modifiers;
		object["key"] = event.key;
		object["text"] = event.text;
		object["auto"] = event.isAutoRepeat;
		object["dx"] = event.angleDelta.x();
		object["dy"] = event.angleDelta.y();
		object["target"] = event.target;
		events.append(object);
	}

	QJsonObject root;
	root["version"] = FORMAT_VERSION;
	root["layout"] = QString::fromStdString(keptLayout);
	root["width"] = this->window_.width();
	root["height"] = this->window_.height();
	root["events"] = events;

	QFile file(QString::fromStdString(recordingPath));
	if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) < 0) {
		error = std::format("'{}' could not be written.", recordingPath);
		return false;
	}

	this->lastPath_ = recordingPath;
	path = recordingPath;
	return true;
}

bool ui::InputRecorder::eventFilter(QObject* object, QEvent* event) {
	// Only what the user did, once: the events the window system delivered to a window, not the copies the widgets get or what a replay sends.
	if (this->isRecording_ && event->spontaneous() && object->isWindowType() && isRecorded(event->type()))
		this->record(event);

	return false;
}

void ui::InputRecorder::record(QEvent* event) {
	Event recorded;
	recorded.type = event->type();
	recorded.time = this->clock_.elapsed();

	const QPoint origin = this->getOrigin();

	if (const auto* mouse = dynamic_cast<QMouseEvent*>(event)) {
		const QPoint global = mouse->globalPosition().toPoint();
		recorded.position = global - origin;
		recorded.button = mouse->button();
		recorded.buttons = static_cast<int>(mouse->buttons().toInt());
		recorded.modifiers = static_cast<int>(mouse->modifiers().toInt());

		if (recorded.type == QEvent::MouseMove) {
			if (recorded.time - this->lastMoveTime_ < MOVE_INTERVAL_MILLISECONDS || recorded.position == this->lastMovePosition_)
				return;

			this->lastMoveTime_ = recorded.time;
			this->lastMovePosition_ = recorded.position;
		} else if (const QWidget* under = QApplication::widgetAt(global)) {
			recorded.target = QString("%1#%2").arg(under->metaObject()->className(), under->objectName());
		}
	} else if (const auto* wheel = dynamic_cast<QWheelEvent*>(event)) {
		recorded.position = wheel->globalPosition().toPoint() - origin;
		recorded.buttons = static_cast<int>(wheel->buttons().toInt());
		recorded.modifiers = static_cast<int>(wheel->modifiers().toInt());
		recorded.angleDelta = wheel->angleDelta();
	} else if (const auto* key = dynamic_cast<QKeyEvent*>(event)) {
		// The keys that start and stop the recorder are not part of what it records.
		if (key->key() == Qt::Key_F9 || key->key() == Qt::Key_F10)
			return;

		recorded.key = key->key();
		recorded.modifiers = static_cast<int>(key->modifiers().toInt());
		recorded.text = key->text();
		recorded.isAutoRepeat = key->isAutoRepeat();
	} else {
		return;
	}

	this->events_.push_back(std::move(recorded));
}

bool ui::InputRecorder::replay(const std::string& path, double speed, std::string& error) {
	if (this->isReplaying_) {
		error = "A replay is already running.";
		return false;
	}

	this->isRecording_ = false;

	QFile file(QString::fromStdString(path));
	if (!file.open(QIODevice::ReadOnly)) {
		error = std::format("'{}' could not be read.", path);
		return false;
	}

	const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
	if (root["version"].toInt() != FORMAT_VERSION) {
		error = std::format("'{}' is not a version {} recording.", path, FORMAT_VERSION);
		return false;
	}

	std::vector<Event> events;
	for (const QJsonValue value : root["events"].toArray()) {
		const QJsonObject object = value.toObject();

		Event event;
		event.type = getTypeFromName(object["type"].toString());
		event.time = object["time"].toVariant().toLongLong();
		event.position = QPoint(object["x"].toInt(), object["y"].toInt());
		event.button = object["button"].toInt();
		event.buttons = object["buttons"].toInt();
		event.modifiers = object["modifiers"].toInt();
		event.key = object["key"].toInt();
		event.text = object["text"].toString();
		event.isAutoRepeat = object["auto"].toBool();
		event.angleDelta = QPoint(object["dx"].toInt(), object["dy"].toInt());
		event.target = object["target"].toString();
		if (event.type != 0)
			events.push_back(std::move(event));
	}

	// The same window and the same layout the recording started from.
	const int width = root["width"].toInt();
	const int height = root["height"].toInt();
	if (width > 0 && height > 0 && (this->window_.width() != width || this->window_.height() != height))
		this->window_.resize(width, height);

	const std::string layout = root["layout"].toString().toStdString();
	if (!layout.empty() && !this->document_.loadLayout(layout)) {
		error = std::format("The layout '{}' that the recording started from could not be opened.", layout);
		return false;
	}

	// Opening the layout started a session; what the replay sends is not part of one.
	this->isRecording_ = false;
	this->events_ = std::move(events);
	this->replayIndex_ = 0;
	this->replaySpeed_ = std::max(speed, 0.01);
	this->grabbed_.clear();
	this->lastWindow_.clear();
	this->isReplaying_ = true;
	++this->replayGeneration_;
	this->clock_.start();

	LOG_INFO(CATEGORY_UI, "Replaying {} input events from '{}'.", this->events_.size(), path);
	this->scheduleNext(this->replayGeneration_);
	return true;
}

void ui::InputRecorder::cancelReplay() {
	this->isReplaying_ = false;
	++this->replayGeneration_;
	this->grabbed_.clear();
}

void ui::InputRecorder::scheduleNext(int generation) {
	if (this->replayIndex_ >= this->events_.size()) {
		this->isReplaying_ = false;
		LOG_INFO(CATEGORY_UI, "The replay of the input is done.");

		// Recording goes on from what the replay left.
		std::string error;
		(void)this->start(error);
		return;
	}

	const qint64 due = static_cast<qint64>(static_cast<double>(this->events_[this->replayIndex_].time) / this->replaySpeed_);
	const int delay = static_cast<int>(std::max<qint64>(0, due - this->clock_.elapsed()));

	QTimer::singleShot(delay, this, [this, generation]() -> void {
		if (generation != this->replayGeneration_ || this->replayIndex_ >= this->events_.size())
			return;

		const Event event = this->events_[this->replayIndex_++];

		// The next one is queued before this one is delivered: a click can open a dialog that runs its own loop until the replay goes on.
		this->scheduleNext(generation);
		this->dispatch(event);
	});
}

void ui::InputRecorder::dispatch(const Event& event) {
	const QPoint global = this->getOrigin() + event.position;
	const auto modifiers = Qt::KeyboardModifiers::fromInt(event.modifiers);

	if (event.type == QEvent::KeyPress || event.type == QEvent::KeyRelease) {
		QWindow* window = nullptr;
		if (const QWidget* popup = QApplication::activePopupWidget())
			window = popup->windowHandle();

		if (!window)
			window = QGuiApplication::focusWindow();

		if (!window)
			window = this->lastWindow_ ? this->lastWindow_.data() : this->window_.windowHandle();

		QKeyEvent key(static_cast<QEvent::Type>(event.type), event.key, modifiers, event.text, event.isAutoRepeat);
		QGuiApplication::sendEvent(window, &key);
		return;
	}

	QWindow* window = this->getWindowAt(global);
	if (!window)
		return;

	this->lastWindow_ = window;
	const QPointF local = window->mapFromGlobal(global);
	const auto buttons = Qt::MouseButtons::fromInt(event.buttons);

	if (event.type == QEvent::Wheel) {
		QWheelEvent wheel(local, global, QPoint(), event.angleDelta, buttons, modifiers, Qt::NoScrollPhase, false);
		QGuiApplication::sendEvent(window, &wheel);
		return;
	}

	if (event.type == QEvent::MouseButtonPress && !this->grabbed_)
		this->grabbed_ = window;

	QMouseEvent mouse(static_cast<QEvent::Type>(event.type), local, local, global, static_cast<Qt::MouseButton>(event.button), buttons, modifiers);
	QGuiApplication::sendEvent(window, &mouse);

	if (event.type == QEvent::MouseButtonRelease && buttons == Qt::NoButton)
		this->grabbed_.clear();
}
