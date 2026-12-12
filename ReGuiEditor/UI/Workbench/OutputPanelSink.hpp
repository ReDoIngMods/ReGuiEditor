#pragma once
#include <Base/Log/LogSink.hpp>

#include <QtCore/QPointer>

namespace ui {
	class OutputPanel;

	// Forwards log records to the panel on the UI thread.
	class OutputPanelSink final : public base::LogSink {
		QPointer<OutputPanel> panel_;
	public:
		explicit OutputPanelSink(OutputPanel* panel) : panel_(panel) {}

		bool open() override { return true; }
		void write(const base::LogRecord& record) override;
	};
}
