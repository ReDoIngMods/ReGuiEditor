#pragma once
#include "PropertyEditors.hpp"

#include <QtCore/QString>

#include <string>

class QLabel;
class QPushButton;

namespace ui {
	class IconCache;

	// Shows a table value as compact JSON and edits it in a dialog.
	class ObjectEditor final : public PropertyEditor {
		IconCache& icons_;
		std::string name_;
		std::string json_;
		QLabel* label_ = nullptr;
		QPushButton* button_ = nullptr;

		void updateLabel();
	public:
		ObjectEditor(IconCache& icons, const std::string& name, QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;
	protected:
		void resizeEvent(QResizeEvent* event) override;
	};
}
