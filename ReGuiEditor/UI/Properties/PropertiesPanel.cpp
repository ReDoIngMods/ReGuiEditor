#include "PropertiesPanel.hpp"

#include "PropertyEditors.hpp"

#include <Editor/Document/Document.hpp>
#include <Editor/Document/Selection.hpp>

#include <UI/Widgets/CollapsibleSection.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtGui/QPalette>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStyle>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <string>

void ui::PropertiesPanel::styleDim(QLabel* label) {
	label->setObjectName("PropertyDim");
	label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
}

ui::PropertiesPanel::PropertiesPanel(editor::Document& document, IconCache& icons, QWidget* parent) : QDockWidget("Properties", parent), selection_(document.getSelection()), icons_(icons) {
	this->setObjectName("PropertiesPanel");

	auto* container = new QWidget(this);
	auto* containerLayout = new QVBoxLayout(container);
	containerLayout->setContentsMargins(0, 0, 0, 0);
	containerLayout->setSpacing(0);

	this->filter_ = new QLineEdit(container);
	this->filter_->setPlaceholderText("Filter properties");
	this->filter_->setClearButtonEnabled(true);
	fixHeight(this->filter_, ROW_HEIGHT);
	this->filter_->setObjectName("PropertiesFilter");

	auto* filterBar = new QWidget(container);
	filterBar->setObjectName("PropertiesFilterBar");
	auto* filterLayout = new QHBoxLayout(filterBar);
	filterLayout->setContentsMargins(SPACE_2, SPACE_1, SPACE_2, SPACE_1);
	filterLayout->addWidget(this->filter_);
	containerLayout->addWidget(filterBar);
	QObject::connect(this->filter_, &QLineEdit::textChanged, this, [this] { this->applyFilter(); });

	this->pages_ = new QStackedWidget(container);
	containerLayout->addWidget(this->pages_, 1);

	this->emptyLabel_ = new QLabel("<b>Nothing selected</b><br>Select a widget in the Explorer or click one in the render view.", this->pages_);
	this->emptyLabel_->setTextFormat(Qt::RichText);
	this->emptyLabel_->setMargin(SPACE_4);
	this->emptyLabel_->setAlignment(Qt::AlignCenter);
	this->emptyLabel_->setWordWrap(true);
	this->emptyLabel_->setEnabled(false);
	this->pages_->addWidget(this->emptyLabel_);

	this->scrollArea_ = new QScrollArea(this->pages_);
	this->scrollArea_->setWidgetResizable(true);
	this->scrollArea_->setFrameShape(QFrame::NoFrame);
	this->scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	this->pages_->addWidget(this->scrollArea_);

	this->setWidget(container);

	this->selection_.onChanged.connect([this] { this->refresh(); });
	this->selection_.onPropertiesChanged.connect([this] { this->refresh(); });

	this->refresh();
}

void ui::PropertiesPanel::clearRows() {
	this->rows_.clear();
	this->groups_.clear();
	this->builtId_.reset();
	this->builtSchema_ = nullptr;

	if (QWidget* old = this->scrollArea_->takeWidget())
		old->deleteLater();
}

void ui::PropertiesPanel::refresh() {
	const std::optional<base::Uuid>& id = this->selection_.getId();
	const editor::PropertySchema* schema = this->selection_.getSchema();

	if (!id || !schema) {
		this->clearRows();
		this->pages_->setCurrentWidget(this->emptyLabel_);
		return;
	}

	if (this->builtSchema_ != schema || this->builtId_ != id) {
		this->clearRows();
		this->rebuild(*schema);
		this->builtId_ = id;
		this->builtSchema_ = schema;
	}

	this->pages_->setCurrentWidget(this->scrollArea_);
	this->updateValues();
}

void ui::PropertiesPanel::rebuild(const editor::PropertySchema& schema) {
	auto* content = new QWidget();
	auto* layout = new QVBoxLayout(content);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	for (const editor::PropertyGroupSchema& group : schema.groups) {
		auto* section = new CollapsibleSection(QString::fromStdString(group.displayName), this->icons_, content);
		if (!group.description.empty())
			section->setHeaderToolTip(QString::fromStdString(group.name + ": " + group.description));

		auto* body = new QVBoxLayout(section->body());
		body->setContentsMargins(0, 0, 0, 0);
		body->setSpacing(0);

		Group groupEntry;
		groupEntry.section = section;
		groupEntry.first = this->rows_.size();

		for (const editor::PropertyDescriptor& descriptor : group.properties) {
			Row row;
			row.key = QString::fromStdString(descriptor.displayName + " " + descriptor.name).toLower();

			row.widget = new QFrame(section->body());
			row.widget->setObjectName("propertyRow");
			row.widget->setMinimumHeight(px(ROW_HEIGHT + 1));

			auto* rowLayout = new QHBoxLayout(row.widget);
			rowLayout->setContentsMargins(0, 0, 0, 1);
			rowLayout->setAlignment(Qt::AlignVCenter);
			rowLayout->setSpacing(0);

			auto* label = new QLabel(QString::fromStdString(descriptor.displayName), row.widget);
			label->setToolTip(QString::fromStdString(descriptor.name + " (" + descriptor.type + "): " + descriptor.description));
			label->setObjectName("PropertyName");
			row.nameLabel = label;
			label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
			rowLayout->addWidget(label, NAME_COLUMN_STRETCH);

			auto* divider = new QFrame(row.widget);
			fixWidth(divider, 1);
			divider->setObjectName("PropertyDivider");
			rowLayout->addWidget(divider);

			row.stack = new QStackedWidget(row.widget);
			row.stack->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
			row.stack->setContentsMargins(SPACE_2, 0, SPACE_2, 0);
			rowLayout->addWidget(row.stack, VALUE_COLUMN_STRETCH);

			auto* nil = new QLabel("nil", row.stack);
			styleDim(nil);
			row.stack->addWidget(nil);

			row.editor = createPropertyEditor(descriptor, row.stack);
			if (row.editor) {
				row.stack->addWidget(row.editor);

				QObject::connect(row.editor, &PropertyEditor::onCommitted, row.editor, [this, name = descriptor.name](const editor::PropertyValue& value) {
					(void)this->selection_.setPropertyValue(name, value);
				});
			} else {
				auto* unsupported = new QLabel(QString::fromStdString("Unsupported type '" + descriptor.type + "'"), row.stack);
				styleDim(unsupported);
				row.stack->addWidget(unsupported);
			}

			body->addWidget(row.widget);
			this->rows_.push_back(row);
		}

		groupEntry.count = this->rows_.size() - groupEntry.first;
		this->groups_.push_back(groupEntry);
		layout->addWidget(section);
	}

	layout->addStretch(1);
	this->scrollArea_->setWidget(content);
	this->applyFilter();
}

void ui::PropertiesPanel::applyFilter() {
	const QString needle = this->filter_->text().trimmed().toLower();

	for (const Group& group : this->groups_) {
		bool any = false;

		for (size_t index = group.first; index < group.first + group.count; ++index) {
			Row& row = this->rows_[index];
			const bool match = row.isShared && (needle.isEmpty() || row.key.contains(needle));
			row.widget->setVisible(match);
			any = any || match;
		}

		group.section->setVisible(any || group.count == 0);
	}
}

void ui::PropertiesPanel::updateValues() {
	const std::vector<editor::PropertyValue>& values = this->selection_.getValues();
	const std::vector<editor::Selection::PropertyState>& states = this->selection_.getPropertyStates();
	const size_t count = std::min(values.size(), this->rows_.size());

	bool visibilityChanged = false;
	for (size_t index = 0; index < this->rows_.size(); ++index) {
		Row& row = this->rows_[index];
		const bool isShared = index >= states.size() || states[index].isShared;
		const bool isMixed = index < states.size() && states[index].isMixed;

		visibilityChanged = visibilityChanged || isShared != row.isShared;
		row.isShared = isShared;

		if (isMixed != row.isMixed) {
			row.isMixed = isMixed;
			row.nameLabel->setProperty("mixed", isMixed);
			row.widget->setToolTip(isMixed ? "The selected widgets have different values. Editing sets all of them." : QString());
			row.nameLabel->style()->unpolish(row.nameLabel);
			row.nameLabel->style()->polish(row.nameLabel);
		}
	}

	if (visibilityChanged)
		this->applyFilter();

	for (size_t index = 0; index < count; ++index) {
		const Row& row = this->rows_[index];
		const editor::PropertyValue& value = values[index];

		if (!value.hasValue) {
			// An editor in use keeps its state; the stack would hide it.
			if (!row.editor || !row.editor->hasInputFocus())
				row.stack->setCurrentIndex(0);

			continue;
		}

		row.stack->setCurrentIndex(1);

		if (row.editor && !row.editor->hasInputFocus())
			row.editor->setValue(value);
	}
}
