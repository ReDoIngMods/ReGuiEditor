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
		void onGestureStarted();  // A drag begins: what is committed until onGestureFinished is one undo step.
		void onGestureFinished();
		void onPickRequested(int mode); // The button of a picker: 0 chooses a converted video, 1 a video to convert
		void onFileDropped(const QString& path);
		void onSizeChanged(); // The editor opened or closed parts of itself; its row needs another height.
	};

	// nullptr when the property type has no editor.
	[[nodiscard]] PropertyEditor* createPropertyEditor(const editor::PropertyDescriptor& descriptor, IconCache& icons, QWidget* parent);
}
