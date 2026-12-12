#include "LuaInputEdit.hpp"

#include "LuaHighlighter.hpp"

#include <UI/Widgets/Spacing.hpp>
#include <UI/Widgets/Scale.hpp>

#include <QtCore/QMimeData>
#include <QtGui/QKeyEvent>
#include <QtGui/QTextCursor>

ui::LuaInputEdit::LuaInputEdit(QWidget* parent) : QPlainTextEdit(parent) {
	this->setObjectName("LuaInput");
	this->setLineWrapMode(QPlainTextEdit::NoWrap);
	this->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	this->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	this->setTabChangesFocus(true);
	fixHeight(this, CONTROL_HEIGHT + SPACE_1);

	new LuaHighlighter(this->document());
}

void ui::LuaInputEdit::showHistory(qsizetype index) {
	if (this->historyIndex_ == static_cast<qsizetype>(this->history_.size()))
		this->draft_ = this->toPlainText();

	this->historyIndex_ = index;
	this->setPlainText(index < static_cast<qsizetype>(this->history_.size()) ? this->history_[static_cast<size_t>(index)] : this->draft_);
	this->moveCursor(QTextCursor::End);
}

void ui::LuaInputEdit::keyPressEvent(QKeyEvent* event) {
	switch (event->key()) {
	case Qt::Key_Return:
	case Qt::Key_Enter: {
		const QString text = this->toPlainText().trimmed();
		if (text.isEmpty())
			return;

		if (this->history_.empty() || this->history_.back() != text)
			this->history_.push_back(text);

		this->historyIndex_ = static_cast<qsizetype>(this->history_.size());
		this->draft_.clear();
		this->clear();

		if (this->onSubmit_)
			this->onSubmit_(text);

		return;
	}
	case Qt::Key_Up:
		if (this->historyIndex_ > 0)
			this->showHistory(this->historyIndex_ - 1);

		return;
	case Qt::Key_Down:
		if (this->historyIndex_ < static_cast<qsizetype>(this->history_.size()))
			this->showHistory(this->historyIndex_ + 1);

		return;
	default:
		QPlainTextEdit::keyPressEvent(event);
	}
}

void ui::LuaInputEdit::insertFromMimeData(const QMimeData* source) {
	// The prompt is one line, so pasted line breaks become spaces.
	QString text = source->text();
	text.replace(QLatin1Char('\r'), QString());
	text.replace(QLatin1Char('\n'), QLatin1Char(' '));
	this->insertPlainText(text);
}
