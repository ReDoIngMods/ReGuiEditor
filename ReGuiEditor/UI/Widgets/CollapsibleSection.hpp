#pragma once
#include <QtWidgets/QWidget>

class QToolButton;

namespace ui {
	class IconCache;

	// A header with a chevron that shows or hides the body below it. Open by default.
	class CollapsibleSection : public QWidget {
		Q_OBJECT

		static constexpr int CHEVRON_SIZE = 12;

		IconCache& icons_;
		QToolButton* header_ = nullptr;
		QWidget* body_ = nullptr;
	public:
		CollapsibleSection(const QString& title, IconCache& icons, QWidget* parent);

		[[nodiscard]] QWidget* body() const { return this->body_; }
		void setHeaderToolTip(const QString& text);

	Q_SIGNALS:
		void onToggled(bool open);
	};
}
