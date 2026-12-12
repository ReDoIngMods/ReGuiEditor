#pragma once
#include "LayoutTreeModel.hpp"

#include <QtCore/QPoint>
#include <QtWidgets/QDockWidget>

#include <unordered_set>

class QLabel;
class QLineEdit;
class QMenu;
class QToolButton;
class QStackedWidget;
class QTreeView;

namespace editor {
	class Document;
}

namespace ui {
	class LayoutFilterProxy;
	class IconCache;
	class Menus;

	class ExplorerPanel : public QDockWidget {
		Q_OBJECT

		editor::Document& document_;
		Menus& menus_;
		IconCache& icons_;

		LayoutTreeModel* model_ = nullptr;
		LayoutFilterProxy* proxy_ = nullptr;
		QTreeView* view_ = nullptr;
		QLineEdit* filterEdit_ = nullptr;
		QToolButton* createButton_ = nullptr;
		QStackedWidget* stack_ = nullptr;
		QLabel* emptyLabel_ = nullptr;

		// Everything not listed is open.
		std::unordered_set<base::Uuid, UuidHash> collapsed_;
		bool restoringExpansion_ = false;
		bool syncingSelection_ = false;

		void buildUi();
		void connectSignals();

		void onTreeChanged();
		void onFilterChanged(const QString& text);
		void onViewSelectionChanged();

		void applyExpansion();
		void syncSelectionFromDocument(bool scrollToSelection);
		void updatePage();

		void fillCreateMenu(QMenu& menu, const base::Uuid& parentId);
		void showContextMenu(const QPoint& viewportPosition);
		void showRootContextMenu(const QPoint& globalPosition);
	public:
		ExplorerPanel(editor::Document& document, Menus& menus, IconCache& icons, QWidget* parent);
	};
}
