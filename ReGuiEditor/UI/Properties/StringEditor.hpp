#pragma once
#include "PropertyEditors.hpp"

#include <string>

class QLineEdit;

namespace ui {
	// A text field. With a picker it also has a button that opens a menu of ways to choose the value, and takes a file dropped on it.
	class StringEditor final : public PropertyEditor {
		QLineEdit* edit_ = nullptr;
		bool edited_ = false;
		bool hasPicker_ = false;
	public:
		StringEditor(const std::string& picker, QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;
		bool eventFilter(QObject* watched, QEvent* event) override;
	};
}
