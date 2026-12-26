#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <QtCore/QString>

#include <optional>
#include <string>

class QPlainTextEdit;

namespace ui {
	class IconCache;

	// Edits a text of several lines, such as the Markdown of a text box.
	class TextEditDialog : public FramelessDialog {
		static constexpr int DIALOG_WIDTH = 640;
		static constexpr int BUTTON_WIDTH = 96;
		static constexpr int VISIBLE_LINES = 22;
		static constexpr int TAB_SPACES = 4;

		QPlainTextEdit* text_ = nullptr;
		std::optional<std::string> result_;

		TextEditDialog(QWidget* parent, IconCache& icons, const QString& title, const std::string& text);
	public:
		// The text after Save; nullopt when the dialog was cancelled.
		[[nodiscard]] static std::optional<std::string> edit(QWidget* parent, IconCache& icons, const QString& title, const std::string& text);
	};
}
