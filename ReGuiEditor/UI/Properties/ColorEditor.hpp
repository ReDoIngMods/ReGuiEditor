#pragma once
#include "PropertyEditors.hpp"

#include <QtCore/QString>
#include <QtGui/QColor>

class QPushButton;

namespace ui {
	class IconCache;
}

namespace ui {
	class ColorEditor final : public PropertyEditor {
		QPushButton* button_ = nullptr;
		QPushButton* text_ = nullptr;
		IconCache& icons_;
		QString name_;
		editor::PropertyValue value_;

		[[nodiscard]] QColor color() const;
		void showColor();
		void openDialog();
	public:
		ColorEditor(IconCache& icons, const QString& name, QWidget* parent);

		void setValue(const editor::PropertyValue& value) override;
	};
}
