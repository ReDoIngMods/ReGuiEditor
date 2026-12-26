#include "MultilineEditor.hpp"

#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/TextEditDialog.hpp>

#include <QtCore/QCoreApplication>
#include <QtCore/QEvent>
#include <QtCore/QTimer>
#include <QtGui/QFocusEvent>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QToolButton>

#include <algorithm>
#include <optional>

ui::MultilineEditor::MultilineEditor(IconCache& icons, const QString& title, QWidget* parent) : PropertyEditor(parent), icons_(icons), name_(title.toStdString()) {
	this->edit_ = new QPlainTextEdit(this);
	this->edit_->setObjectName("PropertyTextArea");
	this->edit_->setLineWrapMode(QPlainTextEdit::NoWrap);
	this->edit_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	this->edit_->setTabChangesFocus(true);
	this->edit_->document()->setDocumentMargin(0);
	this->edit_->installEventFilter(this);
	this->edit_->viewport()->installEventFilter(this);

	// No focus, so that the panel may refresh the value once the window is closed.
	this->button_ = new QToolButton(this);
	this->button_->setObjectName("PropertyPicker");
	this->button_->setText(QStringLiteral("\u2026"));
	this->button_->setToolTip("Edit in a larger window");
	this->button_->setFocusPolicy(Qt::NoFocus);
	fixSize(this->button_, CONTROL_HEIGHT, CONTROL_HEIGHT);

	auto* layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setAlignment(Qt::AlignTop);
	layout->addWidget(this->edit_, 1);
	layout->addWidget(this->button_, 0, Qt::AlignTop);

	QObject::connect(this->button_, &QToolButton::clicked, this, [this]() -> void { this->openWindow(); });
	QObject::connect(this->edit_, &QPlainTextEdit::textChanged, this, [this]() -> void {
		// Only what the user types counts: setValue changes the text too.
		if (this->edit_->hasFocus())
			this->edited_ = true;

		this->fitHeight();
	});

	this->fitHeight();
}

void ui::MultilineEditor::fitHeight() {
	const int lines = std::max(1, this->edit_->blockCount());
	this->edit_->setVerticalScrollBarPolicy(lines > MAX_VISIBLE_LINES ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);

	// The line height, the padding of the style sheet above and below and the border.
	const int visible = std::min(lines, MAX_VISIBLE_LINES);
	const int height = std::max(px(CONTROL_HEIGHT), visible * this->edit_->fontMetrics().lineSpacing() + px(PADDING) * 2 + 2);
	if (height == this->edit_->height() && lines == this->lines_)
		return;

	this->lines_ = lines;
	this->edit_->setFixedHeight(height);
	this->updateGeometry();
	Q_EMIT this->onSizeChanged();
}

void ui::MultilineEditor::commit() {
	if (!this->edited_)
		return;

	this->edited_ = false;

	editor::PropertyValue value;
	value.hasValue = true;
	value.text = this->edit_->toPlainText().toStdString();
	this->text_ = value.text;
	Q_EMIT this->onCommitted(value);
}

void ui::MultilineEditor::revert() {
	this->edit_->setPlainText(QString::fromStdString(this->text_));
	this->edited_ = false;
}

void ui::MultilineEditor::openWindow() {
	const std::optional<std::string> edited = TextEditDialog::edit(this->window(), this->icons_, QString::fromStdString("Edit " + this->name_), this->edit_->toPlainText().toStdString());
	if (!edited)
		return;

	editor::PropertyValue value;
	value.hasValue = true;
	value.text = *edited;
	this->text_ = value.text;
	this->edit_->setPlainText(QString::fromStdString(value.text));
	this->edited_ = false;
	Q_EMIT this->onCommitted(value);
}

void ui::MultilineEditor::setValue(const editor::PropertyValue& value) {
	this->text_ = value.text;
	this->edited_ = false;

	const QString text = QString::fromStdString(value.text);
	if (this->edit_->toPlainText() != text)
		this->edit_->setPlainText(text);
}

bool ui::MultilineEditor::eventFilter(QObject* watched, QEvent* event) {
	// A text that scrolls keeps the wheel: at its first or last line the wheel would otherwise go on to the panel, which then scrolls away from under the mouse.
	if (watched == this->edit_->viewport() && event->type() == QEvent::Wheel) {
		QScrollBar* bar = this->edit_->verticalScrollBar();
		if (bar->maximum() > bar->minimum()) {
			QCoreApplication::sendEvent(bar, event);
			event->accept();
			return true;
		}

		return false;
	}

	if (watched != this->edit_)
		return PropertyEditor::eventFilter(watched, event);

	switch (event->type()) {
	case QEvent::KeyPress: {
		const auto* key = static_cast<QKeyEvent*>(event);
		const bool isEnter = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;

		// Shift+Enter is a new line, which the text field does itself.
		if (isEnter && !(key->modifiers() & Qt::ShiftModifier)) {
			this->commit();
			return true;
		}

		if (key->key() == Qt::Key_Escape) {
			this->revert();
			this->edit_->clearFocus();
			return true;
		}

		break;
	}
	case QEvent::FocusIn:
		// A click puts the caret where it was clicked; the keyboard selects all, so that typing replaces the text.
		if (static_cast<QFocusEvent*>(event)->reason() != Qt::MouseFocusReason)
			QTimer::singleShot(0, this->edit_, &QPlainTextEdit::selectAll);

		break;
	case QEvent::FocusOut:
		this->commit();
		break;
	default:
		break;
	}

	return PropertyEditor::eventFilter(watched, event);
}
