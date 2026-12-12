#pragma once
#include "PropertyEditors.hpp"

class QLineEdit;

namespace ui {
	class StringEditor final : public PropertyEditor {
		QLineEdit* edit_ = nullptr;
		bool edited_ = false;
	public:
		explicit StringEditor(QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;
	};
}
