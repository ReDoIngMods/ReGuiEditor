#include "PropertyEditors.hpp"

#include "BooleanEditor.hpp"
#include "ColorEditor.hpp"
#include "CompoundEditor.hpp"
#include "EnumEditor.hpp"
#include "MultilineEditor.hpp"
#include "NumbersEditor.hpp"
#include "ObjectEditor.hpp"
#include "StringEditor.hpp"

#include <QtWidgets/QApplication>

#include <optional>
#include <string>
#include <utility>

bool ui::PropertyEditor::hasInputFocus() const {
	const QWidget* focused = QApplication::focusWidget();
	return focused && (focused == this || this->isAncestorOf(focused));
}

ui::PropertyEditor* ui::createPropertyEditor(const editor::PropertyDescriptor& descriptor, IconCache& icons, QWidget* parent) {
	const std::string& type = descriptor.type;

	if (type == "String" && descriptor.picker == "multiline")
		return new MultilineEditor(icons, QString::fromStdString(descriptor.displayName), parent);
	if (type == "String")
		return new StringEditor(descriptor.picker, parent);
	if (type == "Enum")
		return new EnumEditor(descriptor.options, parent);
	if (type == "Boolean")
		return new BooleanEditor(parent);
	if (type == "Integer")
		return new NumbersEditor(1, 1, true, {}, parent, descriptor.hasRange ? std::optional<std::pair<double, double>>(std::pair{ descriptor.minimum, descriptor.maximum }) : std::nullopt);
	if (type == "Float")
		return new NumbersEditor(1, 1, false, {}, parent, descriptor.hasRange ? std::optional<std::pair<double, double>>(std::pair{ descriptor.minimum, descriptor.maximum }) : std::nullopt);
	if (type == "UDim" || type == "Vector2" || type == "Vector3" || type == "UDim2")
		return new CompoundEditor(type, icons, parent);
	if (type == "Color")
		return new ColorEditor(icons, QString::fromStdString(descriptor.displayName), parent);
	if (type == "Object")
		return new ObjectEditor(icons, descriptor.name, parent);

	return nullptr;
}
