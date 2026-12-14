#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <QtCore/QString>

#include <optional>
#include <string>

class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace ui {
	class IconCache;

	// Edits a JSON object or array as text. Save is only possible while the text is valid.
	class JsonEditDialog : public FramelessDialog {
		static constexpr int DIALOG_WIDTH = 560;
		static constexpr int BUTTON_WIDTH = 96;
		static constexpr int VISIBLE_LINES = 16;
		static constexpr int TAB_SPACES = 4;

		QPlainTextEdit* text_ = nullptr;
		QLabel* error_ = nullptr;
		QPushButton* save_ = nullptr;
		std::optional<std::string> result_;

		JsonEditDialog(QWidget* parent, IconCache& icons, const QString& title, const std::string& json);

		// Parses the text; the compact JSON when it is an object or an array, otherwise the reason is shown.
		[[nodiscard]] std::optional<std::string> validate();
	public:
		// The compact JSON text after Save; nullopt when the dialog was cancelled.
		[[nodiscard]] static std::optional<std::string> edit(QWidget* parent, IconCache& icons, const QString& title, const std::string& json);
	};
}
