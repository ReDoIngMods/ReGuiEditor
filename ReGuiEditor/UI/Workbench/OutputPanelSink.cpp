#include "OutputPanelSink.hpp"

#include "OutputPanel.hpp"

#include <QtCore/QMetaObject>
#include <QtCore/QString>

#include <string_view>

void ui::OutputPanelSink::write(const base::LogRecord& record) {
	const auto convert = [](std::string_view text) -> QString {
		return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
	};

	const QString header = convert(record.header);
	const QString tag = convert(record.tag);
	const QString message = convert(record.message);

	OutputPanel* panel = this->panel_.data();
	if (!panel)
		return;

	QMetaObject::invokeMethod(panel, [panel = this->panel_, severity = static_cast<int>(record.severity), header, tag, message]() -> void {
		if (panel)
			panel->append(severity, header, tag, message);
	}, Qt::QueuedConnection);
}
