#pragma once
#include "PropertyEditors.hpp"

#include <string>
#include <vector>

class QComboBox;

namespace ui {
	class EnumEditor final : public PropertyEditor {
		QComboBox* combo_ = nullptr;
	public:
		EnumEditor(const std::vector<std::string>& options, QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;

		[[nodiscard]] bool eventFilter(QObject* watched, QEvent* event) override;
	};
}
