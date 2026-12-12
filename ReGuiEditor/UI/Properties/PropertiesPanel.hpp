#pragma once
#include <UI/Widgets/Spacing.hpp>

#include <Base/Uuid/Uuid.hpp>

#include <QtWidgets/QDockWidget>

#include <optional>
#include <vector>

class QLabel;
class QLineEdit;
class QScrollArea;
class QStackedWidget;

namespace editor {
	class Document;
	class Selection;
	struct PropertySchema;
}

namespace ui {
	class IconCache;
	class PropertyEditor;
	class CollapsibleSection;

	class PropertiesPanel : public QDockWidget {
		Q_OBJECT

		static constexpr int ROW_HEIGHT = CONTROL_HEIGHT + SPACE_1;
		static constexpr int NAME_COLUMN_STRETCH = 45;
		static constexpr int VALUE_COLUMN_STRETCH = 55;

		// One property row; the stack shows "nil" or the editor.
		struct Row {
			QWidget* widget = nullptr;
			QWidget* nameLabel = nullptr;
			QStackedWidget* stack = nullptr;
			PropertyEditor* editor = nullptr; // nullptr for an unsupported type
			QString key;                      // lower-case display name and name, for the filter
			bool isShared = true;             // False hides the row: not every selected widget has the property
			bool isMixed = false;             // The selected widgets differ in the value
		};

		// A group header and its rows [first, first + count) in rows_.
		struct Group {
			CollapsibleSection* section = nullptr;
			size_t first = 0;
			size_t count = 0;
		};

		editor::Selection& selection_;
		IconCache& icons_;

		QStackedWidget* pages_ = nullptr;
		QLabel* emptyLabel_ = nullptr;
		QScrollArea* scrollArea_ = nullptr;
		QLineEdit* filter_ = nullptr;

		std::vector<Row> rows_; // flat property order
		std::vector<Group> groups_;
		std::optional<base::Uuid> builtId_;
		const editor::PropertySchema* builtSchema_ = nullptr;

		static void styleDim(QLabel* label);

		void applyFilter();
		void refresh();
		void rebuild(const editor::PropertySchema& schema);
		void updateValues();
		void clearRows();
	public:
		PropertiesPanel(editor::Document& document, IconCache& icons, QWidget* parent);
	};
}
