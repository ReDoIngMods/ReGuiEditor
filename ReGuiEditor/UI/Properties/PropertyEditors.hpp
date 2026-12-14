#pragma once
#include <UI/Widgets/Spacing.hpp>

#include <Editor/Document/LayoutTypes.hpp>

#include <QtWidgets/QWidget>

namespace ui {
	class IconCache;

	// Edits the value of one property. setValue is a programmatic update and never emits onCommitted.
	class PropertyEditor : public QWidget {
		Q_OBJECT
	protected:
		static constexpr int LINE_HEIGHT = CONTROL_HEIGHT;
	public:
		explicit PropertyEditor(QWidget* parent) : QWidget(parent) {}

		virtual void setValue(const editor::PropertyValue& value) = 0;

		// True while the user is working in this editor; the panel then leaves it alone.
		[[nodiscard]] bool hasInputFocus() const;

	Q_SIGNALS:
		void onCommitted(const editor::PropertyValue& value);
		void onSizeChanged(); // The editor opened or closed parts of itself; its row needs another height.
	};

	// nullptr when the property type has no editor.
	[[nodiscard]] PropertyEditor* createPropertyEditor(const editor::PropertyDescriptor& descriptor, IconCache& icons, QWidget* parent);
}
