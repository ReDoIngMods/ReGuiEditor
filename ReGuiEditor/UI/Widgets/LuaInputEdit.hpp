#pragma once
#include <QtWidgets/QPlainTextEdit>

#include <functional>
#include <vector>

namespace ui {
	class LuaHighlighter;

	// A one-line Lua prompt: syntax coloured, Enter submits, Up and Down walk through earlier lines.
	class LuaInputEdit : public QPlainTextEdit {
		std::function<void(const QString&)> onSubmit_;
		std::vector<QString> history_;
		qsizetype historyIndex_ = 0; // history_.size() is the line being typed
		QString draft_;

		void showHistory(qsizetype index);
	protected:
		void keyPressEvent(QKeyEvent* event) override;
		void insertFromMimeData(const QMimeData* source) override;
	public:
		explicit LuaInputEdit(QWidget* parent = nullptr);

		void setOnSubmit(std::function<void(const QString&)> onSubmit) { this->onSubmit_ = std::move(onSubmit); }
	};
}
