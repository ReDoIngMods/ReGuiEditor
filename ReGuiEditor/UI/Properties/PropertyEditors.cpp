#include "PropertyEditors.hpp"

#include "BooleanEditor.hpp"
#include "ColorEditor.hpp"
#include "EnumEditor.hpp"
#include "NumbersEditor.hpp"
#include "ObjectEditor.hpp"
#include "StringEditor.hpp"

#include <QtWidgets/QApplication>

#include <string>

bool ui::PropertyEditor::hasInputFocus() const {
	const QWidget* focused = QApplication::focusWidget();
	return focused && (focused == this || this->isAncestorOf(focused));
}

ui::PropertyEditor* ui::createPropertyEditor(const editor::PropertyDescriptor& descriptor, IconCache& icons, QWidget* parent) {
	const std::string& type = descriptor.type;

	if (type == "String")
		return new StringEditor(parent);
	if (type == "Enum")
		return new EnumEditor(descriptor.options, parent);
	if (type == "Boolean")
		return new BooleanEditor(parent);
	if (type == "Integer")
		return new NumbersEditor(1, 1, true, {}, parent);
	if (type == "Float")
		return new NumbersEditor(1, 1, false, {}, parent);
	if (type == "UDim")
		return new NumbersEditor(1, 2, false, { "S", "O" }, parent);
	if (type == "Vector2")
		return new NumbersEditor(1, 2, false, { "X", "Y" }, parent);
	if (type == "Vector3")
		return new NumbersEditor(1, 3, false, { "X", "Y", "Z" }, parent);
	if (type == "UDim2")
		return new NumbersEditor(2, 2, false, {}, parent);
	if (type == "Color")
		return new ColorEditor(icons, QString::fromStdString(descriptor.displayName), parent);
	if (type == "Object")
		return new ObjectEditor(icons, descriptor.name, parent);

	return nullptr;
}
