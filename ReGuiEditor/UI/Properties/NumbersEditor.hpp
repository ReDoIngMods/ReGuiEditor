#pragma once
#include "PropertyEditors.hpp"

#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QString>

#include <optional>
#include <utility>
#include <vector>

class QLabel;
class QSlider;

namespace ui {
	class NumberField;

	// Integer and Float: one number. Vector2, Vector3, UDim: a row of numbers. UDim2: two labelled rows (scale, offset).
	class NumbersEditor final : public PropertyEditor {
		static constexpr double FLOAT_DRAG_SPEED = 0.1;
		static constexpr double INTEGER_DRAG_SPEED = 1.0;
		static constexpr int COMPONENT_SPACING = SPACE_1;
		static constexpr int SLIDER_STEPS = 1000;
		static constexpr int SLIDER_STRETCH = 3;
		static constexpr int FIELD_STRETCH = 2;

		size_t count_ = 1;
		std::vector<NumberField*> fields_;
		editor::PropertyValue value_;

		// A number with a range has a slider beside the field.
		QSlider* slider_ = nullptr;
		double minimum_ = 0.0;
		double maximum_ = 1.0;
		bool integer_ = false;

		// The letter in front of a number: the axis (X, Y, Z) or part (S = scale, O = offset) it edits. The style sheet colours it.
		[[nodiscard]] static QLabel* makeAxisTag(const QString& letter, QWidget* parent);

		void commit(size_t index, double number);
		void updateSlider();
	public:
		NumbersEditor(size_t rows, size_t columns, bool integer, std::vector<QString> columnTags, QWidget* parent, std::optional<std::pair<double, double>> range = std::nullopt);

		void setValue(const editor::PropertyValue& value) override;

		// Moves the ends of the slider (a number with a range); the value is shown again against the new ends.
		void setRange(double minimum, double maximum);
	};
}
