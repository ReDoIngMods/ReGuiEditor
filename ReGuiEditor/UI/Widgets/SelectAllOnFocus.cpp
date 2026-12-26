#include "SelectAllOnFocus.hpp"

#include <QtCore/QEvent>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtGui/QFocusEvent>
#include <QtWidgets/QLineEdit>

ui::SelectAllOnFocus::SelectAllOnFocus(QLineEdit& edit, bool selectsOnClick) : QObject(&edit), selectsOnClick_(selectsOnClick) {
	edit.installEventFilter(this);
}

void ui::SelectAllOnFocus::install(QLineEdit* edit, Click click) {
	new SelectAllOnFocus(*edit, click == Click::SelectAll);
}

bool ui::SelectAllOnFocus::eventFilter(QObject* object, QEvent* event) {
	auto* edit = static_cast<QLineEdit*>(object);

	switch (event->type()) {
	case QEvent::FocusIn:
		// A click places the cursor after the focus came, so the selection waits for the button to come up.
		if (static_cast<QFocusEvent*>(event)->reason() == Qt::MouseFocusReason)
			this->isArmed_ = this->selectsOnClick_;
		else
			QTimer::singleShot(0, edit, &QLineEdit::selectAll);

		break;
	case QEvent::MouseButtonRelease:
		if (this->isArmed_) {
			this->isArmed_ = false;
			QTimer::singleShot(0, edit, [edit = QPointer<QLineEdit>(edit)]() -> void {
				if (edit && edit->hasFocus() && !edit->hasSelectedText())
					edit->selectAll();
			});
		}

		break;
	case QEvent::FocusOut:
		this->isArmed_ = false;
		break;
	default:
		break;
	}

	return false;
}
