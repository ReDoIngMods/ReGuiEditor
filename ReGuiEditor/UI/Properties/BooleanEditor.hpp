#pragma once
#include "PropertyEditors.hpp"

class QCheckBox;

namespace ui {
	class BooleanEditor final : public PropertyEditor {
		QCheckBox* check_ = nullptr;
	public:
		explicit BooleanEditor(QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;
	};
}
