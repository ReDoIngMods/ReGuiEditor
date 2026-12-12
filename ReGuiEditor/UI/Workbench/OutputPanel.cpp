#include "OutputPanel.hpp"

#include "OutputPanelSink.hpp"

#include <UI/Widgets/LuaInputEdit.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <Platform/Config/Configuration.hpp>

#include <Base/Log/Logger.hpp>

#include <Scripting/LuaRuntime.hpp>

#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QTextCharFormat>
#include <QtGui/QTextCursor>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>

ui::OutputPanel::OutputPanel(scripting::LuaRuntime& lua, QWidget* parent) : QDockWidget("Output", parent), lua_(lua) {
	this->setObjectName("OutputPanel");

	this->level_ = new QComboBox(this);
	this->level_->addItems({ "All messages", "Warnings and errors", "Errors only" });

	this->filter_ = new QLineEdit(this);
	this->filter_->setPlaceholderText("Filter...");
	this->filter_->setClearButtonEnabled(true);

	QToolButton* clear = new QToolButton(this);
	clear->setText("Clear");

	QHBoxLayout* top = new QHBoxLayout();
	top->setContentsMargins(SPACE_2, SPACE_1, SPACE_2, SPACE_1);
	top->setSpacing(SPACE_1);
	top->addWidget(this->level_);
	top->addWidget(this->filter_, 1);
	top->addWidget(clear);

	this->view_ = new QPlainTextEdit(this);
	this->view_->setReadOnly(true);
	this->view_->setMaximumBlockCount(this->maxEntries_);
	this->view_->setObjectName("OutputView");
	this->view_->setLineWrapMode(QPlainTextEdit::NoWrap);

	this->prompt_ = new LuaInputEdit(this);
	this->prompt_->setPlaceholderText("Run Lua code");
	this->prompt_->setOnSubmit([this](const QString& code) -> void { this->runCode(code); });

	QWidget* body = new QWidget(this);
	QVBoxLayout* layout = new QVBoxLayout(body);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	layout->addLayout(top);
	layout->addWidget(this->view_, 1);
	layout->addWidget(this->prompt_);
	this->setWidget(body);

	QObject::connect(this->level_, &QComboBox::currentIndexChanged, this, [this]() -> void { this->rebuildView(); });
	QObject::connect(this->filter_, &QLineEdit::textChanged, this, [this]() -> void { this->rebuildView(); });
	QObject::connect(clear, &QToolButton::clicked, this, [this]() -> void {
		this->entries_.clear();
		this->view_->clear();
	});
}

void ui::OutputPanel::applySettings(const platform::Configuration& config) {
	QFont font(QStringLiteral("Consolas"));
	font.setPixelSize(config.consoleFontSize);
	font.setStyleHint(QFont::Monospace);
	this->view_->setFont(font);
	this->prompt_->setFont(font);

	this->view_->setLineWrapMode(config.consoleWordWrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
	this->showTimestamps_ = config.consoleShowTimestamps;
	this->autoScroll_ = config.consoleAutoScroll;

	this->maxEntries_ = std::max(1, config.consoleMaxEntries);
	this->view_->setMaximumBlockCount(this->maxEntries_);

	const size_t limit = static_cast<size_t>(this->maxEntries_);
	if (this->entries_.size() > limit)
		this->entries_.erase(this->entries_.begin(), this->entries_.end() - static_cast<std::ptrdiff_t>(limit));

	this->rebuildView();
}

void ui::OutputPanel::attachToLogger() {
	base::Logger::getInstance().addSink(std::make_unique<OutputPanelSink>(this));
}

bool ui::OutputPanel::accepts(const Entry& entry) const {
	const int level = this->level_->currentIndex();
	if (level == 1 && entry.severity < 1)
		return false;

	if (level == 2 && entry.severity < 2)
		return false;

	const QString filter = this->filter_->text();
	return filter.isEmpty() || entry.message.contains(filter, Qt::CaseInsensitive) || entry.tag.contains(filter, Qt::CaseInsensitive);
}

void ui::OutputPanel::appendToView(const Entry& entry) {
	QTextCharFormat headerFormat;
	headerFormat.setForeground(QColor(0x6E, 0x73, 0x7B));

	// Colour per log category, picked by a stable hash of its name.
	static const QColor categoryColors[] = {
		QColor(0x6C, 0xA6, 0xFF), QColor(0x5C, 0xD6, 0x8A), QColor(0xC7, 0x8B, 0xFF), QColor(0x3C, 0xD2, 0xC8),
		QColor(0xFF, 0x9F, 0x6B), QColor(0xE8, 0xD3, 0x5B), QColor(0xFF, 0x7F, 0xB8), QColor(0x9A, 0xB8, 0xFF)
	};

	const qsizetype tagEnd = entry.tag.indexOf(QLatin1Char(']'));
	const QString category = tagEnd >= 0 ? entry.tag.left(tagEnd + 1) : entry.tag;
	const QString severityLabel = tagEnd >= 0 ? entry.tag.mid(tagEnd + 1) : QString();

	uint hash = 2166136261u;
	for (const QChar character : category)
		hash = (hash ^ character.unicode()) * 16777619u;

	QTextCharFormat tagFormat;
	tagFormat.setForeground(categoryColors[hash % (sizeof(categoryColors) / sizeof(categoryColors[0]))]);
	QTextCharFormat severityFormat;
	QTextCharFormat messageFormat;
	messageFormat.setForeground(QColor(0xE3, 0xE5, 0xE8));
	if (entry.severity >= 2) {
		severityFormat.setForeground(QColor(0xFF, 0x6B, 0x6B));
		messageFormat.setForeground(QColor(0xFF, 0x8A, 0x80));
	} else if (entry.severity == 1) {
		severityFormat.setForeground(QColor(0xF2, 0xB1, 0x4C));
		messageFormat.setForeground(QColor(0xF5, 0xC6, 0x73));
	}

	QTextCursor cursor(this->view_->document());
	cursor.movePosition(QTextCursor::End);
	if (!this->view_->document()->isEmpty())
		cursor.insertBlock();

	if (this->showTimestamps_ && !entry.header.isEmpty())
		cursor.insertText(entry.header + QLatin1Char(' '), headerFormat);

	if (!category.isEmpty())
		cursor.insertText(category, tagFormat);

	if (!severityLabel.isEmpty())
		cursor.insertText(severityLabel, severityFormat);

	if (!entry.tag.isEmpty())
		cursor.insertText(QStringLiteral(" "), messageFormat);

	cursor.insertText(entry.message, messageFormat);
}

void ui::OutputPanel::append(int severity, const QString& header, const QString& tag, const QString& message) {
	Entry entry{ severity, header, tag, message };

	if (this->entries_.size() >= static_cast<size_t>(this->maxEntries_))
		this->entries_.erase(this->entries_.begin());

	this->entries_.push_back(entry);
	if (!this->accepts(entry))
		return;

	QScrollBar* bar = this->view_->verticalScrollBar();
	const bool atEnd = bar->value() >= bar->maximum() - 4;

	this->appendToView(entry);
	if (atEnd && this->autoScroll_)
		bar->setValue(bar->maximum());
}

void ui::OutputPanel::rebuildView() {
	this->view_->clear();
	for (const Entry& entry : this->entries_) {
		if (this->accepts(entry))
			this->appendToView(entry);
	}

	QScrollBar* bar = this->view_->verticalScrollBar();
	bar->setValue(bar->maximum());
}

void ui::OutputPanel::runCode(const QString& code) {
	this->appendNote(0, QString("> %1").arg(code));

	(void)this->lua_.runString(code.toStdString());
}
