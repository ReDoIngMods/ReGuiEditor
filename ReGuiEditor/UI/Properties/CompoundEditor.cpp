#include "CompoundEditor.hpp"

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/NumberField.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/SelectAllOnFocus.hpp>

#include <QtCore/QRegularExpression>
#include <QtGui/QColor>
#include <QtGui/QIcon>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <memory>

ui::CompoundEditor::Spec ui::CompoundEditor::makeVector(const QString& labels, size_t first) {
	Spec spec;
	spec.first = first;
	spec.count = static_cast<size_t>(labels.size());
	for (qsizetype index = 0; index < labels.size(); ++index) {
		Spec leaf;
		leaf.label = labels.sliced(index, 1);
		leaf.axis = leaf.label.toLower();
		leaf.first = first + static_cast<size_t>(index);
		spec.children.push_back(std::move(leaf));
	}

	return spec;
}

ui::CompoundEditor::Spec ui::CompoundEditor::makeUDim(const QString& label, const QString& axis, size_t first) {
	Spec spec;
	spec.label = label;
	spec.axis = axis;
	spec.first = first;
	spec.count = 2;

	Spec scale;
	scale.label = "Scale";
	scale.axis = "s";
	scale.first = first;
	spec.children.push_back(std::move(scale));

	Spec offset;
	offset.label = "Offset";
	offset.axis = "o";
	offset.first = first + 1;
	offset.isOffset = true;
	spec.children.push_back(std::move(offset));
	return spec;
}

ui::CompoundEditor::CompoundEditor(const std::string& type, IconCache& icons, QWidget* parent) : PropertyEditor(parent), icons_(icons) {
	if (type == "Vector2") {
		this->root_ = makeVector("XY", 0);
	} else if (type == "Vector3") {
		this->root_ = makeVector("XYZ", 0);
	} else if (type == "UDim") {
		this->root_ = makeUDim("", "", 0);
	} else {
		this->root_.first = 0;
		this->root_.count = 4;
		this->root_.children.push_back(makeUDim("X", "x", 0));
		this->root_.children.push_back(makeUDim("Y", "y", 2));
	}

	this->value_.numbers.assign(this->root_.count, 0.0);

	auto* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setAlignment(Qt::AlignVCenter);
	layout->setSpacing(SPACE_1);
	this->build(this->root_, this, layout);
}

QString ui::CompoundEditor::formatNumber(double value) {
	return QString::number(value, 'g', 6);
}

QString ui::CompoundEditor::format(const Spec& spec) const {
	if (spec.children.empty())
		return formatNumber(this->value_.numbers[spec.first]);

	QStringList parts;
	for (const Spec& child : spec.children)
		parts.push_back(this->format(child));

	// A group of numbers is a value in braces; a group of groups is the values one after the other.
	return spec.children.front().children.empty() ? "{" + parts.join(", ") + "}" : parts.join(", ");
}

std::vector<ui::CompoundEditor::Token> ui::CompoundEditor::parseTokens(const QString& text) {
	// A number, and after it an s (scale) or o (offset) that says which part of a UDim it is.
	static const QRegularExpression TOKEN(R"(([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)\s*([sSoO](?![A-Za-z]))?)");

	std::vector<Token> tokens;
	for (const QRegularExpressionMatch& match : TOKEN.globalMatch(text)) {
		Token token;
		token.value = match.captured(1).toDouble();
		token.unit = match.captured(2).isEmpty() ? '\0' : match.captured(2).front().toLower().toLatin1();
		tokens.push_back(token);
	}

	return tokens;
}

void ui::CompoundEditor::collectLeaves(const Spec& spec, std::vector<const Spec*>& leaves) {
	if (spec.children.empty()) {
		leaves.push_back(&spec);
		return;
	}

	for (const Spec& child : spec.children)
		collectLeaves(child, leaves);
}

void ui::CompoundEditor::build(const Spec& spec, QWidget* parent, QVBoxLayout* into) {
	const auto makeTag = [parent](const Spec& tagged) -> QLabel* {
		auto* tag = new QLabel(tagged.label, parent);
		tag->setObjectName("PropertyAxis");
		tag->setProperty("axis", tagged.axis);
		return tag;
	};

	if (spec.children.empty()) {
		auto* line = new QHBoxLayout();
		line->setContentsMargins(0, 0, 0, 0);
		line->setSpacing(SPACE_1);
		if (!spec.label.isEmpty())
			line->addWidget(makeTag(spec));

		auto* field = new NumberField(parent);
		field->setDecimals(-1);
		field->setDragSpeed(0.1);
		field->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		line->addWidget(field, 1);
		into->addLayout(line);

		const size_t index = spec.first;
		this->fields_.push_back(field);
		QObject::connect(field, &NumberField::onCommitted, this, [this, index](double number) -> void {
			this->value_.numbers[index] = number;
			this->commit();
		});
		this->refreshers_.push_back([this, field, index]() -> void { field->setValue(this->value_.numbers[index]); });
		return;
	}

	auto* header = new QHBoxLayout();
	header->setContentsMargins(0, 0, 0, 0);
	header->setSpacing(SPACE_1);

	auto* arrow = new QToolButton(parent);
	arrow->setAutoRaise(true);
	arrow->setCheckable(true);
	arrow->setCursor(Qt::PointingHandCursor);
	arrow->setObjectName("PropertyExpand");
	const QColor tint(0xD0, 0xD3, 0xD8);
	const QIcon closedIcon = this->icons_.icon("$RGE_DATA/Icons/fluent/chevron-right.svg", SPACE_4, tint);
	const QIcon openIcon = this->icons_.icon("$RGE_DATA/Icons/fluent/chevron-down.svg", SPACE_4, tint);
	arrow->setIcon(closedIcon);
	arrow->setIconSize(QSize(px(SPACE_4), px(SPACE_4)));
	fixSize(arrow, SPACE_4 + SPACE_1, CONTROL_HEIGHT);
	header->addWidget(arrow);

	if (!spec.label.isEmpty())
		header->addWidget(makeTag(spec));

	auto* summary = new QLineEdit(parent);
	summary->setObjectName("PropertyInput");
	fixHeight(summary, CONTROL_HEIGHT);
	SelectAllOnFocus::install(summary);
	header->addWidget(summary, 1);
	into->addLayout(header);

	const auto edited = std::make_shared<bool>(false);
	QObject::connect(summary, &QLineEdit::textEdited, this, [edited]() -> void { *edited = true; });
	QObject::connect(summary, &QLineEdit::editingFinished, this, [this, spec, summary, edited]() -> void {
		if (!*edited)
			return;

		*edited = false;
		this->applyText(spec, summary->text());
	});

	this->refreshers_.push_back([this, spec, summary, edited]() -> void {
		*edited = false;
		summary->setText(this->format(spec));
		summary->setCursorPosition(0);
	});

	// The parts open below the line, indented.
	auto* body = new QWidget(parent);
	auto* bodyLayout = new QVBoxLayout(body);
	bodyLayout->setContentsMargins(px(INDENT), 0, 0, 0);
	bodyLayout->setSpacing(SPACE_1);
	body->setVisible(false);
	for (const Spec& child : spec.children)
		this->build(child, body, bodyLayout);

	into->addWidget(body);

	QObject::connect(arrow, &QToolButton::toggled, this, [this, arrow, body, openIcon, closedIcon](bool open) -> void {
		arrow->setIcon(open ? openIcon : closedIcon);
		body->setVisible(open);

		// The layout learns the new size before the row asks for it, also when a part inside a part closes.
		this->layout()->invalidate();
		this->layout()->activate();
		this->updateGeometry();
		Q_EMIT this->onSizeChanged();
	});

}

void ui::CompoundEditor::applyText(const Spec& spec, const QString& text) {
	const std::vector<Token> tokens = parseTokens(text);
	if (tokens.empty()) {
		this->refresh();
		return;
	}

	std::vector<const Spec*> leaves;
	collectLeaves(spec, leaves);
	const bool isUDim = std::ranges::any_of(leaves, [](const Spec* leaf) -> bool { return leaf->isOffset; });

	const auto set = [this](const Spec* leaf, double value) -> void { this->value_.numbers[leaf->first] = value; };

	if (!isUDim) {
		// Vectors: one number goes everywhere, several fill the parts in order.
		for (size_t index = 0; index < leaves.size(); ++index) {
			if (tokens.size() == 1)
				set(leaves[index], tokens.front().value);
			else if (index < tokens.size())
				set(leaves[index], tokens[index].value);
		}

		this->commit();
		return;
	}

	// UDims come as scale and offset one after the other.
	// One number for a UDim, or one for each axis of a UDim2: 2s is a scale and 16o an offset; without a letter a fraction up to 1 is most likely a scale, anything else pixels.
	const bool isPerAxis = leaves.size() == 4 && tokens.size() == 2;
	if (tokens.size() == 1 || isPerAxis) {
		for (size_t index = 0; index + 1 < leaves.size(); index += 2) {
			const Token& token = isPerAxis ? tokens[index / 2] : tokens.front();
			const bool isScale = token.unit == 's' || (token.unit == '\0' && token.value > 0.0 && token.value <= 1.0);
			set(leaves[index], isScale ? token.value : 0.0);
			set(leaves[index + 1], isScale ? 0.0 : token.value);
		}

		this->commit();
		return;
	}

	size_t cursor = 0;
	for (size_t index = 0; index + 1 < leaves.size() && cursor < tokens.size(); index += 2) {
		const Token first = tokens[cursor++];
		const Token* second = cursor < tokens.size() ? &tokens[cursor] : nullptr;

		// A letter on either number says which is which; without letters the scale comes first.
		const bool isFirstOffset = first.unit == 'o' || (first.unit == '\0' && second && second->unit == 's');
		if (isFirstOffset) {
			set(leaves[index + 1], first.value);
			if (second && second->unit != 'o') {
				set(leaves[index], second->value);
				++cursor;
			}
		} else {
			set(leaves[index], first.value);
			if (second && second->unit != 's') {
				set(leaves[index + 1], second->value);
				++cursor;
			}
		}
	}

	this->commit();
}

void ui::CompoundEditor::commit() {
	this->value_.hasValue = true;
	this->refresh();
	Q_EMIT this->onCommitted(this->value_);
}

void ui::CompoundEditor::refresh() {
	for (const std::function<void()>& refresher : this->refreshers_)
		refresher();
}

void ui::CompoundEditor::setValue(const editor::PropertyValue& value) {
	this->value_ = value;
	this->value_.numbers.resize(this->root_.count, 0.0);
	this->refresh();
}
