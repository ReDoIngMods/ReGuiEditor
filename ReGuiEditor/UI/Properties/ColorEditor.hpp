#pragma once
#include "PropertyEditors.hpp"

#include <QtGui/QColor>

class QPushButton;

namespace ui {
	class ColorEditor final : public PropertyEditor {
		QPushButton* button_ = nullptr;
		QPushButton* text_ = nullptr;
		editor::PropertyValue value_;

		[[nodiscard]] QColor color() const;
		void showColor();
		void openDialog();
	public:
		explicit ColorEditor(QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;
	};
}
