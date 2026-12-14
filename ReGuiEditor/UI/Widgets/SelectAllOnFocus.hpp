#pragma once
#include <QtCore/QObject>

class QLineEdit;

namespace ui {
	// Selects the whole text of a line edit when it gets the focus, also when the focus came from a click, so typing replaces the value.
	class SelectAllOnFocus final : public QObject {
		bool isArmed_ = false;

		explicit SelectAllOnFocus(QLineEdit& edit);
	public:
		static void install(QLineEdit* edit);

		bool eventFilter(QObject* object, QEvent* event) override;
	};
}
