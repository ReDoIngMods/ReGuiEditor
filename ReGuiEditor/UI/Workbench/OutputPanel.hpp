#pragma once
#include <QtCore/QString>
#include <QtWidgets/QDockWidget>

#include <vector>

class QComboBox;
class QLineEdit;
class QPlainTextEdit;

namespace ui {
	class LuaInputEdit;
}

namespace platform {
	struct Configuration;
}

namespace scripting {
	class LuaRuntime;
}

namespace ui {
	// The log, plus a prompt that runs Lua code.
	class OutputPanel : public QDockWidget {
		Q_OBJECT

		struct Entry {
			int severity;
			QString header;
			QString tag;
			QString message;
		};

		static constexpr int DEFAULT_MAX_ENTRIES = 5000;

		scripting::LuaRuntime& lua_;

		int maxEntries_ = DEFAULT_MAX_ENTRIES;
		bool showTimestamps_ = true;
		bool autoScroll_ = true;

		std::vector<Entry> entries_;
		QPlainTextEdit* view_ = nullptr;
		QLineEdit* filter_ = nullptr;
		QComboBox* level_ = nullptr;
		LuaInputEdit* prompt_ = nullptr;

		[[nodiscard]] bool accepts(const Entry& entry) const;
		void appendToView(const Entry& entry);
		void rebuildView();
		void runCode(const QString& code);
	public:
		OutputPanel(scripting::LuaRuntime& lua, QWidget* parent);

		// Every log record from now on appears here. Safe to call from any thread.
		void attachToLogger();

		// Font, wrapping, history length and the other console settings.
		void applySettings(const platform::Configuration& config);

		void append(int severity, const QString& header, const QString& tag, const QString& message);

		// A line of the user's own, e.g. an echoed command.
		void appendNote(int severity, const QString& message) { this->append(severity, QString(), QString(), message); }
	};
}
