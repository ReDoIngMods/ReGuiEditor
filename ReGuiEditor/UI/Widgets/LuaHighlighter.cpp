#include "LuaHighlighter.hpp"

#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtGui/QColor>
#include <QtGui/QTextCharFormat>

QTextCharFormat ui::LuaHighlighter::makeFormat(const QColor& color) {
	QTextCharFormat format;
	format.setForeground(color);
	return format;
}

bool ui::LuaHighlighter::isWordStart(QChar character) {
	return character.isLetter() || character == QLatin1Char('_');
}

bool ui::LuaHighlighter::isWordPart(QChar character) {
	return character.isLetterOrNumber() || character == QLatin1Char('_');
}

void ui::LuaHighlighter::highlightBlock(const QString& text) {
	static const QTextCharFormat keywordFormat = makeFormat(QColor(0xC5, 0x86, 0xC0));
	static const QTextCharFormat literalFormat = makeFormat(QColor(0x56, 0x9C, 0xD6));
	static const QTextCharFormat numberFormat = makeFormat(QColor(0xB5, 0xCE, 0xA8));
	static const QTextCharFormat stringFormat = makeFormat(QColor(0xCE, 0x91, 0x78));
	static const QTextCharFormat commentFormat = makeFormat(QColor(0x6A, 0x99, 0x55));
	static const QTextCharFormat callFormat = makeFormat(QColor(0xDC, 0xDC, 0xAA));

	static const QSet<QString> keywords = {
		"and", "break", "do", "else", "elseif", "end", "for", "function", "goto", "if", "in",
		"local", "not", "or", "repeat", "return", "then", "until", "while"
	};
	static const QSet<QString> literals = { "nil", "true", "false" };

	const qsizetype length = text.size();
	qsizetype index = 0;

	while (index < length) {
		const QChar character = text[index];

		// A comment runs to the end of the line.
		if (character == QLatin1Char('-') && index + 1 < length && text[index + 1] == QLatin1Char('-')) {
			this->setFormat(static_cast<int>(index), static_cast<int>(length - index), commentFormat);
			return;
		}

		if (character == QLatin1Char('"') || character == QLatin1Char('\'')) {
			qsizetype end = index + 1;
			while (end < length && text[end] != character)
				end += text[end] == QLatin1Char('\\') ? 2 : 1;

			end = qMin(end + 1, length);
			this->setFormat(static_cast<int>(index), static_cast<int>(end - index), stringFormat);
			index = end;
			continue;
		}

		if (character.isDigit() || (character == QLatin1Char('.') && index + 1 < length && text[index + 1].isDigit())) {
			qsizetype end = index + 1;
			while (end < length && (text[end].isLetterOrNumber() || text[end] == QLatin1Char('.')))
				++end;

			this->setFormat(static_cast<int>(index), static_cast<int>(end - index), numberFormat);
			index = end;
			continue;
		}

		if (isWordStart(character)) {
			qsizetype end = index + 1;
			while (end < length && isWordPart(text[end]))
				++end;

			const QString word = text.mid(index, end - index);
			if (keywords.contains(word)) {
				this->setFormat(static_cast<int>(index), static_cast<int>(end - index), keywordFormat);
			} else if (literals.contains(word)) {
				this->setFormat(static_cast<int>(index), static_cast<int>(end - index), literalFormat);
			} else {
				qsizetype next = end;
				while (next < length && text[next] == QLatin1Char(' '))
					++next;

				if (next < length && text[next] == QLatin1Char('('))
					this->setFormat(static_cast<int>(index), static_cast<int>(end - index), callFormat);
			}

			index = end;
			continue;
		}

		++index;
	}
}
