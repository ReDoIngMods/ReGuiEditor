#pragma once
#include <Editor/Document/LayoutTypes.hpp>

#include <QtCore/QString>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QListWidget>

#include <set>
#include <vector>

class QLabel;
class QLineEdit;

namespace editor {
	class Document;
}

namespace scripting {
	class LuaRuntime;
}

namespace ui {
	class IconCache;

	// The widget types as a list: a click adds one where the selection says, a drag drops it on the Explorer or the canvas.
	class ToolboxList final : public QListWidget {
	public:
		explicit ToolboxList(QWidget* parent) : QListWidget(parent) {}

	protected:
		[[nodiscard]] QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override;
	};

	class ToolboxPanel : public QDockWidget {
		Q_OBJECT

		editor::Document& document_;
		IconCache& icons_;
		scripting::LuaRuntime& lua_;

		QLineEdit* search_ = nullptr;
		ToolboxList* list_ = nullptr;
		QLabel* hint_ = nullptr; // What the widget under the mouse is for.
		QString tool_;
		std::set<QString> folded_; // The categories that are closed.
		std::vector<editor::WidgetTypeInfo> types_;

		void reload();
		void fill();
		void applyFolds();
		void showHint(const QListWidgetItem* item);
	public:
		ToolboxPanel(editor::Document& document, IconCache& icons, scripting::LuaRuntime& lua, QWidget* parent);

		// Lets go of the chosen widget type, as when it was used.
		void clearTool();

	Q_SIGNALS:
		// The type the user picked to draw on the canvas, or an empty text when the pick was undone.
		void onToolChanged(const QString& type);

		// A type that is not drawn on the canvas (a UI component) was clicked: it is to be added to the selected widget right away.
		void onInsertRequested(const QString& type);

		// The "Addons" button was pressed.
		void onManageAddonsRequested();
	};
}
