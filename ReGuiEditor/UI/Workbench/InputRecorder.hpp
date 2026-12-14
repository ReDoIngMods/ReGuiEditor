#pragma once
#include <QtCore/QElapsedTimer>
#include <QtCore/QObject>
#include <QtCore/QPoint>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtGui/QWindow>

#include <cstddef>
#include <string>
#include <vector>

class QWidget;

namespace editor {
	class Document;
}

namespace ui {
	// Records the mouse and keyboard the user gives the editor and plays them back, so a problem that needs the real input can be repeated.
	// The editor records all the time: a session starts with every layout that is opened and keeps the input since, so that a problem can be saved after it happened.
	// A recording is a .rgrec file (JSON) with the layout the session started from next to it. Positions are relative to the main window.
	// Not covered: shortcuts (a key goes to the focused widget, not to the shortcut map) and drags that start in the system's drag and drop.
	class InputRecorder final : public QObject {
		static constexpr int MOVE_INTERVAL_MILLISECONDS = 8;
		static constexpr int FORMAT_VERSION = 1;

		struct Event {
			int type = 0; // QEvent::Type
			qint64 time = 0;
			QPoint position;
			int button = 0;
			int buttons = 0;
			int modifiers = 0;
			int key = 0;
			QString text;
			bool isAutoRepeat = false;
			QPoint angleDelta;
			QString target; // What was under the mouse when recorded; shown in the log to see where a replay went elsewhere.
		};

		QWidget& window_;
		editor::Document& document_;

		bool isRecording_ = false;
		bool isReplaying_ = false;
		QElapsedTimer clock_;
		std::vector<Event> events_;
		qint64 lastMoveTime_ = -MOVE_INTERVAL_MILLISECONDS;
		QPoint lastMovePosition_;
		std::string startLayout_;
		std::string lastPath_;

		size_t replayIndex_ = 0;
		double replaySpeed_ = 1.0;
		std::string replayLayout_;
		QPointer<QWindow> grabbed_;
		QPointer<QWindow> lastWindow_;
		int replayGeneration_ = 0;

		[[nodiscard]] static const char* getTypeName(int type);
		[[nodiscard]] static int getTypeFromName(const QString& name);
		[[nodiscard]] static bool isRecorded(int type);
		[[nodiscard]] static std::string getDirectory();

		[[nodiscard]] QPoint getOrigin() const;
		[[nodiscard]] QWindow* getWindowAt(const QPoint& global) const;
		void record(QEvent* event);
		void scheduleNext(int generation);
		void dispatch(const Event& event);
	public:
		explicit InputRecorder(QWidget& window, editor::Document& document);

		[[nodiscard]] bool isRecording() const { return this->isRecording_; }
		[[nodiscard]] bool isReplaying() const { return this->isReplaying_; }
		[[nodiscard]] size_t getEventCount() const { return this->events_.size(); }
		[[nodiscard]] size_t getReplayPosition() const { return this->replayIndex_; }
		[[nodiscard]] const std::string& getLastPath() const { return this->lastPath_; }

		// Starts a session: the layout as it is now is kept, so a replay starts from the same place, and what was recorded before is dropped.
		[[nodiscard]] bool start(std::string& error);

		// Ends the session and writes the recording. `path` is where it went.
		[[nodiscard]] bool stop(std::string& path, std::string& error);

		[[nodiscard]] bool replay(const std::string& path, double speed, std::string& error);
		void cancelReplay();

		bool eventFilter(QObject* object, QEvent* event) override;
	};
}
