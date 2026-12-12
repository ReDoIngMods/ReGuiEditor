#pragma once
#include <UI/Widgets/DimmedDialog.hpp>

#include <QtCore/QString>

class QLabel;

namespace ui {
	// "Please wait" card. It cannot be dismissed; the task closes it.
	class BusyDialog final : public DimmedDialog {
		static constexpr int DIALOG_WIDTH = 360;

		QLabel* detail_ = nullptr;
	protected:
		void reject() override;
	public:
		static constexpr int SHOW_DELAY_MILLISECONDS = 150;

		BusyDialog(QWidget* parent, const QString& message);

		void setDetail(const QString& text);
		void finish();
	};
}
