#pragma once
#include <QtCore/QChar>
#include <QtGui/QColor>
#include <QtGui/QSyntaxHighlighter>
#include <QtGui/QTextCharFormat>

namespace ui {
	// Colours Lua source line by line: keywords, literals, numbers, strings, comments and called names.
	class LuaHighlighter : public QSyntaxHighlighter {
		[[nodiscard]] static QTextCharFormat makeFormat(const QColor& color);
		[[nodiscard]] static bool isWordStart(QChar character);
		[[nodiscard]] static bool isWordPart(QChar character);
	protected:
		void highlightBlock(const QString& text) override;
	public:
		explicit LuaHighlighter(QTextDocument* document) : QSyntaxHighlighter(document) {}
	};
}
