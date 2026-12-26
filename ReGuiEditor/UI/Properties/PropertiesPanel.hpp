#pragma once
#include <UI/Widgets/Spacing.hpp>

#include <Base/Uuid/Uuid.hpp>

#include <QtWidgets/QDockWidget>

#include <functional>
#include <optional>
#include <string>
#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QScrollArea;
class QStackedWidget;
class QVBoxLayout;

namespace editor {
	class Document;
	class Selection;
	struct CustomProperty;
	struct PropertySchema;
}

namespace ui {
	class IconCache;
	class PropertyEditor;
	class CollapsibleSection;

	class PropertiesPanel : public QDockWidget {
		Q_OBJECT
	public:
		// Chooses the value of a string property that has a picker (`picker` is its kind, like "video").
		// `mode` is 0 to choose a converted file, 1 to choose a file to convert and -1 when `droppedPath` was dropped on the field. Empty: the user chose nothing.
		using ValuePicker = std::function<std::optional<std::string>(const std::string& picker, int mode, const QString& droppedPath, const std::string& property)>;
	private:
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
			std::string name;
			std::string maximumFrom;          // The property whose value is the end of the slider, or empty
			bool isShared = true;             // False hides the row: not every selected widget has the property
			bool isMixed = false;             // The selected widgets differ in the value
		};

		// A group header and its rows [first, first + count) in rows_.
		struct Group {
			CollapsibleSection* section = nullptr;
			size_t first = 0;
			size_t count = 0;
		};

		// One custom property row.
		struct CustomRow {
			QWidget* widget = nullptr;
			PropertyEditor* editor = nullptr;
			std::string name;
			std::string type;
		};

		editor::Selection& selection_;
		IconCache& icons_;
		ValuePicker valuePicker_;

		QStackedWidget* pages_ = nullptr;
		QLabel* emptyLabel_ = nullptr;
		QScrollArea* scrollArea_ = nullptr;
		QLineEdit* filter_ = nullptr;

		std::vector<Row> rows_; // flat property order
		std::vector<Group> groups_;

		CollapsibleSection* customSection_ = nullptr;
		QVBoxLayout* customRowsLayout_ = nullptr;
		QLineEdit* customNameEdit_ = nullptr;
		QComboBox* customTypeCombo_ = nullptr;
		std::vector<CustomRow> customRows_;
		std::optional<base::Uuid> builtId_;
		const editor::PropertySchema* builtSchema_ = nullptr;

		static void styleDim(QLabel* label);

		void applyFilter();
		void refresh();
		void rebuild(const editor::PropertySchema& schema);
		void updateValues();
		void clearRows();

		void buildCustomSection(QWidget* content, QVBoxLayout* layout);
		void rebuildCustomRows(const std::vector<editor::CustomProperty>& properties);
		void updateCustomProperties();
		void addCustomProperty();
	public:
		PropertiesPanel(editor::Document& document, IconCache& icons, QWidget* parent);

		void setValuePicker(ValuePicker picker) { this->valuePicker_ = std::move(picker); }
	};
}
