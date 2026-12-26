#pragma once
#include "PropertyEditors.hpp"

#include <string>

class QPlainTextEdit;
class QToolButton;

namespace ui {
	class IconCache;

	// A text that may have several lines. It looks like a text field with one line and grows with the lines up to a few, and then scrolls.
	// Enter commits, Shift+Enter starts a new line, Escape goes back to the committed text, and a button opens a larger window for long texts.
	class MultilineEditor final : public PropertyEditor {
		static constexpr int MAX_VISIBLE_LINES = 6;
		static constexpr int PADDING = 3; // above and below the text; the style sheet has the same

		IconCache& icons_;
		std::string name_;
		std::string text_; // What is committed.
		QPlainTextEdit* edit_ = nullptr;
		QToolButton* button_ = nullptr;
		bool edited_ = false;
		int lines_ = 1;

		void fitHeight();
		void commit();
		void revert();
		void openWindow();
	public:
		MultilineEditor(IconCache& icons, const QString& title, QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;
		bool eventFilter(QObject* watched, QEvent* event) override;
	};
}
