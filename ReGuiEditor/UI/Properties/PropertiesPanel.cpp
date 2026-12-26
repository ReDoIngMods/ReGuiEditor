#include "PropertiesPanel.hpp"

#include "NumbersEditor.hpp"
#include "PropertyEditors.hpp"

#include <Editor/Document/Document.hpp>
#include <Editor/Document/Selection.hpp>

#include <UI/Widgets/CollapsibleSection.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/SelectAllOnFocus.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <UI/Widgets/IconCache.hpp>

#include <QtCore/QTimer>
#include <QtGui/QPalette>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStyle>
#include <QtWidgets/QToolButton>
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
	SelectAllOnFocus::install(this->filter_, SelectAllOnFocus::Click::PlaceCaret);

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
	this->customRows_.clear();
	this->customSection_ = nullptr;
	this->customRowsLayout_ = nullptr;
	this->customNameEdit_ = nullptr;
	this->customTypeCombo_ = nullptr;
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
	this->updateCustomProperties();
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
			row.name = descriptor.name;
			row.maximumFrom = descriptor.maximumFrom;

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

			row.editor = createPropertyEditor(descriptor, this->icons_, row.stack);
			if (row.editor) {
				row.stack->addWidget(row.editor);

				// A two line editor (Position, Size) must not be squeezed to one line when the panel is short.
				row.widget->setMinimumHeight(std::max(px(ROW_HEIGHT + 1), row.editor->sizeHint().height() + px(SPACE_1)));

				QObject::connect(row.editor, &PropertyEditor::onCommitted, row.editor, [this, name = descriptor.name](const editor::PropertyValue& value) {
					(void)this->selection_.setPropertyValue(name, value);
				});
				if (!descriptor.picker.empty()) {
					const auto choose = [this, name = descriptor.name, picker = descriptor.picker](int mode, const QString& droppedPath) {
						if (!this->valuePicker_)
							return;

						const std::optional<std::string> chosen = this->valuePicker_(picker, mode, droppedPath, name);
						if (!chosen)
							return;

						editor::PropertyValue value;
						value.hasValue = true;
						value.text = *chosen;
						(void)this->selection_.setPropertyValue(name, value);
					};

					QObject::connect(row.editor, &PropertyEditor::onPickRequested, row.editor, [choose](int mode) { choose(mode, QString()); });
					// The drop callback blocks the program the file came from (Explorer) until it returns, and the choosing opens dialogs: it waits for the next turn of the event loop.
					QObject::connect(row.editor, &PropertyEditor::onFileDropped, row.editor, [choose, editor = row.editor](const QString& path) {
						QTimer::singleShot(0, editor, [choose, path]() { choose(-1, path); });
					});
				}

				QObject::connect(row.editor, &PropertyEditor::onGestureStarted, row.editor, [this]() { this->selection_.beginChangeGroup(); });
				QObject::connect(row.editor, &PropertyEditor::onGestureFinished, row.editor, [this]() { this->selection_.endChangeGroup(); });

				// An editor that opens its parts needs a taller row.
				QObject::connect(row.editor, &PropertyEditor::onSizeChanged, row.widget, [this, rowWidget = row.widget, editor = row.editor]() {
					const auto resize = [this, rowWidget, editor]() {
						rowWidget->setMinimumHeight(std::max(px(ROW_HEIGHT + 1), editor->sizeHint().height() + px(SPACE_1)));
						rowWidget->resize(rowWidget->width(), rowWidget->minimumHeight());
						rowWidget->updateGeometry();
					};

					resize();
					QTimer::singleShot(0, rowWidget, resize);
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

	this->buildCustomSection(content, layout);

	layout->addStretch(1);
	this->scrollArea_->setWidget(content);
	this->applyFilter();
}

void ui::PropertiesPanel::buildCustomSection(QWidget* content, QVBoxLayout* layout) {
	this->customSection_ = new CollapsibleSection("Custom Properties", this->icons_, content);
	this->customSection_->setHeaderToolTip("JsonGui values that this widget type has no property for, like NeedMouse or onClick. They are written into the layout as they are.");

	auto* body = new QVBoxLayout(this->customSection_->body());
	body->setContentsMargins(0, 0, 0, 0);
	body->setSpacing(0);

	auto* rowsHost = new QWidget(this->customSection_->body());
	this->customRowsLayout_ = new QVBoxLayout(rowsHost);
	this->customRowsLayout_->setContentsMargins(0, 0, 0, 0);
	this->customRowsLayout_->setSpacing(0);
	body->addWidget(rowsHost);

	auto* addRow = new QFrame(this->customSection_->body());
	addRow->setObjectName("propertyRow");
	auto* addLayout = new QHBoxLayout(addRow);
	addLayout->setContentsMargins(SPACE_2, SPACE_1, SPACE_2, SPACE_1);
	addLayout->setSpacing(SPACE_1);

	this->customNameEdit_ = new QLineEdit(addRow);
	this->customNameEdit_->setPlaceholderText("Name, like NeedMouse");
	this->customNameEdit_->setObjectName("PropertyInput");
	SelectAllOnFocus::install(this->customNameEdit_, SelectAllOnFocus::Click::PlaceCaret);
	fixHeight(this->customNameEdit_, CONTROL_HEIGHT);
	addLayout->addWidget(this->customNameEdit_, 1);

	this->customTypeCombo_ = new QComboBox(addRow);
	this->customTypeCombo_->addItem("Text", "String");
	this->customTypeCombo_->addItem("Number", "Float");
	this->customTypeCombo_->addItem("Boolean", "Boolean");
	this->customTypeCombo_->addItem("Object", "Object");
	fixHeight(this->customTypeCombo_, CONTROL_HEIGHT);
	addLayout->addWidget(this->customTypeCombo_);

	auto* addButton = new QPushButton("Add", addRow);
	addButton->setObjectName("PropertyAdd");
	fixHeight(addButton, CONTROL_HEIGHT);
	addLayout->addWidget(addButton);
	body->addWidget(addRow);

	QObject::connect(addButton, &QPushButton::clicked, this, [this] { this->addCustomProperty(); });
	QObject::connect(this->customNameEdit_, &QLineEdit::returnPressed, this, [this] { this->addCustomProperty(); });

	layout->addWidget(this->customSection_);
}

void ui::PropertiesPanel::addCustomProperty() {
	const std::string name = this->customNameEdit_->text().trimmed().toStdString();
	const std::string type = this->customTypeCombo_->currentData().toString().toStdString();
	if (name.empty())
		return;

	for (const editor::CustomProperty& existing : this->selection_.getCustomProperties()) {
		if (existing.name == name) {
			this->customNameEdit_->selectAll();
			return;
		}
	}

	editor::PropertyValue value;
	value.hasValue = true;
	if (type == "Float")
		value.numbers.assign(1, 0.0);
	else if (type == "Object")
		value.text = "{}";

	if (this->selection_.setCustomProperty(name, type, value))
		this->customNameEdit_->clear();
}

void ui::PropertiesPanel::rebuildCustomRows(const std::vector<editor::CustomProperty>& properties) {
	while (QLayoutItem* item = this->customRowsLayout_->takeAt(0)) {
		if (QWidget* widget = item->widget())
			widget->deleteLater();

		delete item;
	}

	this->customRows_.clear();

	QWidget* host = this->customRowsLayout_->parentWidget();
	const QColor tint(0x8B, 0x8F, 0x96);

	for (const editor::CustomProperty& property : properties) {
		CustomRow row;
		row.name = property.name;
		row.type = property.type;

		row.widget = new QFrame(host);
		row.widget->setObjectName("propertyRow");
		row.widget->setMinimumHeight(px(ROW_HEIGHT + 1));

		auto* rowLayout = new QHBoxLayout(row.widget);
		rowLayout->setContentsMargins(0, 0, 0, 1);
		rowLayout->setAlignment(Qt::AlignVCenter);
		rowLayout->setSpacing(0);

		auto* label = new QLabel(QString::fromStdString(property.name), row.widget);
		label->setToolTip(QString::fromStdString(property.name + " (" + property.type + ")"));
		label->setObjectName("PropertyName");
		label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		rowLayout->addWidget(label, NAME_COLUMN_STRETCH);

		auto* divider = new QFrame(row.widget);
		fixWidth(divider, 1);
		divider->setObjectName("PropertyDivider");
		rowLayout->addWidget(divider);

		auto* valueHost = new QWidget(row.widget);
		valueHost->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		auto* valueLayout = new QHBoxLayout(valueHost);
		valueLayout->setContentsMargins(SPACE_2, 0, SPACE_1, 0);
		valueLayout->setSpacing(SPACE_1);

		editor::PropertyDescriptor descriptor;
		descriptor.name = property.name;
		descriptor.type = property.type;

		row.editor = createPropertyEditor(descriptor, this->icons_, valueHost);
		valueLayout->addWidget(row.editor, 1);
		row.editor->setValue(property.value);

		QObject::connect(row.editor, &PropertyEditor::onCommitted, row.editor, [this, name = property.name, type = property.type](const editor::PropertyValue& value) {
			(void)this->selection_.setCustomProperty(name, type, value);
		});

		auto* remove = new QToolButton(valueHost);
		remove->setObjectName("PropertyRemove");
		remove->setToolTip("Remove the custom property");
		remove->setIcon(this->icons_.icon("$RGE_DATA/Icons/trash.svg", SPACE_3, tint));
		remove->setIconSize(QSize(px(SPACE_3), px(SPACE_3)));
		fixSize(remove, CONTROL_HEIGHT, CONTROL_HEIGHT);
		valueLayout->addWidget(remove);

		QObject::connect(remove, &QToolButton::clicked, this, [this, name = property.name] {
			(void)this->selection_.removeCustomProperty(name);
		});

		rowLayout->addWidget(valueHost, VALUE_COLUMN_STRETCH);

		this->customRowsLayout_->addWidget(row.widget);
		this->customRows_.push_back(row);
	}
}

void ui::PropertiesPanel::updateCustomProperties() {
	if (!this->customSection_)
		return;

	const bool isSupported = this->selection_.supportsCustomProperties();
	this->customSection_->setVisible(isSupported);
	if (!isSupported)
		return;

	const std::vector<editor::CustomProperty>& properties = this->selection_.getCustomProperties();

	bool sameRows = properties.size() == this->customRows_.size();
	for (size_t index = 0; sameRows && index < properties.size(); ++index)
		sameRows = properties[index].name == this->customRows_[index].name && properties[index].type == this->customRows_[index].type;

	if (!sameRows) {
		this->rebuildCustomRows(properties);
		return;
	}

	for (size_t index = 0; index < properties.size(); ++index) {
		const CustomRow& row = this->customRows_[index];
		if (!row.editor->hasInputFocus())
			row.editor->setValue(properties[index].value);
	}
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

	// A slider whose end is another property goes up to that property's value on this widget.
	for (const Row& row : this->rows_) {
		if (row.maximumFrom.empty() || !row.editor)
			continue;

		const auto source = std::find_if(this->rows_.begin(), this->rows_.end(), [&](const Row& other) -> bool { return other.name == row.maximumFrom; });
		const size_t sourceIndex = static_cast<size_t>(source - this->rows_.begin());
		if (source == this->rows_.end() || sourceIndex >= count || !values[sourceIndex].hasValue || values[sourceIndex].numbers.empty())
			continue;

		if (auto* numbers = dynamic_cast<NumbersEditor*>(row.editor))
			numbers->setRange(0.0, values[sourceIndex].numbers[0]);
	}
}
