#pragma once
#include <QtCore/QObject>

class QLineEdit;

namespace ui {
	// Selects the whole text of a line edit when it gets the focus, so typing replaces the value.
	class SelectAllOnFocus final : public QObject {
		bool isArmed_ = false;
		bool selectsOnClick_ = true;

		SelectAllOnFocus(QLineEdit& edit, bool selectsOnClick);
	public:
		enum class Click {
			SelectAll, // A click selects all, too: for short values that are replaced more often than they are changed (numbers, colours).
			PlaceCaret // A click puts the caret where it was clicked, as in any text field; only the keyboard (Tab) selects all: for text that is edited in places.
		};

		static void install(QLineEdit* edit, Click click = Click::SelectAll);

		bool eventFilter(QObject* object, QEvent* event) override;
	};
}
