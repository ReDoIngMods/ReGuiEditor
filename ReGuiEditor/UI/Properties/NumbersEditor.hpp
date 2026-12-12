#pragma once
#include "PropertyEditors.hpp"

#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QString>

#include <vector>

class QLabel;

namespace ui {
	class NumberField;

	// Integer and Float: one number. Vector2, Vector3, UDim: a row of numbers. UDim2: two labelled rows (scale, offset).
	class NumbersEditor final : public PropertyEditor {
		static constexpr double FLOAT_DRAG_SPEED = 0.1;
		static constexpr double INTEGER_DRAG_SPEED = 1.0;
		static constexpr int COMPONENT_SPACING = SPACE_1;

		size_t count_ = 1;
		std::vector<NumberField*> fields_;
		editor::PropertyValue value_;

		// The letter in front of a number: the axis (X, Y, Z) or part (S = scale, O = offset) it edits. The style sheet colours it.
		[[nodiscard]] static QLabel* makeAxisTag(const QString& letter, QWidget* parent);

		void commit(size_t index, double number);
	public:
		NumbersEditor(size_t rows, size_t columns, bool integer, std::vector<QString> columnTags, QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;
	};
}
