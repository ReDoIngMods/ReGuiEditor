#pragma once
#include <QtWidgets/QDialog>

namespace ui {
	class DimOverlay;

	// A dialog that darkens the window it belongs to while it is open. Both fade in and out.
	class DimmedDialog : public QDialog {
		DimOverlay* overlay_ = nullptr;
		bool isClosing_ = false;
		bool dimsParent_ = true;
	public:
		// Not every dialog is modal; one that stays beside the window (settings) leaves it undimmed.
		DimmedDialog(QWidget* parent, Qt::WindowFlags flags, bool dimsParent = true);

		// The overlay is shown before the dialog so that the dialog stays on top of it.
		void setVisible(bool visible) override;

		// Fades out first, then closes. The result is the one of the first call.
		void done(int result) override;
	};
}
