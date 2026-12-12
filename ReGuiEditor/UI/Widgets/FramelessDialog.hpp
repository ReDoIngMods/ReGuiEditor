#pragma once
#include <UI/Widgets/DimmedDialog.hpp>

namespace ui {
	class IconCache;

	// A dialog drawn with the editor's own title bar. Build the dialog's content on body().
	class FramelessDialog : public DimmedDialog {
		QWidget* body_ = nullptr;
	public:
		FramelessDialog(QWidget* parent, IconCache& icons, bool dimsParent = true);

		[[nodiscard]] QWidget* body() const { return this->body_; }
	};
}
