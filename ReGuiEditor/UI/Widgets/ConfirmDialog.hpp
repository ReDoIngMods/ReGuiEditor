#pragma once
#include <UI/Widgets/FramelessDialog.hpp>

#include <QtCore/QString>

#include <string>
#include <vector>

namespace ui {
	class IconCache;

	struct ConfirmButton {
		QString text;
		bool isDefault = false; // Enter presses it
	};

	// A question with a few answers, in the editor's own window style.
	class ConfirmDialog : public FramelessDialog {
		static constexpr int DIALOG_WIDTH = 416;
		static constexpr int BUTTON_WIDTH = 96;
		static constexpr int ICON_SIZE = 32;

		int answer_ = -1;

		ConfirmDialog(QWidget* parent, IconCache& icons, const QString& title, const QString& message, const std::string& iconPath, const std::vector<ConfirmButton>& buttons);
	public:
		// The index of the pressed button; -1 when the dialog was closed without an answer.
		[[nodiscard]] static int ask(QWidget* parent, IconCache& icons, const QString& title, const QString& message, const std::string& iconPath, const std::vector<ConfirmButton>& buttons);
	};
}
