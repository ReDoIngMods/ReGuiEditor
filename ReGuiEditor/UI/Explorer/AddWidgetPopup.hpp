#pragma once
#include <Editor/Document/LayoutTypes.hpp>

#include <QtCore/QPoint>
#include <QtWidgets/QFrame>

#include <functional>
#include <string>
#include <vector>

class QLineEdit;
class QListWidget;

namespace ui {
	class IconCache;

	// A popup with a search box and the widget types under it. Typing narrows the list, Enter or a click picks the first or the clicked type.
	class AddWidgetPopup final : public QFrame {
		static constexpr int POPUP_WIDTH = 288;
		static constexpr int LIST_HEIGHT = 320;
		static constexpr int ICON_SIZE = 16;
	public:
		// The role of a list item that holds the type name of its widget.
		static constexpr int TYPE_ROLE = Qt::UserRole + 1;
		static constexpr int HEADER_ROLE = Qt::UserRole + 2; // On the row of a category: its name.
		static constexpr int DESCRIPTION_ROLE = Qt::UserRole + 3;

		// Fills a list with the types that contain `needle`, in a section per category; the headers cannot be selected. Selects the first type.
		static void fillList(QListWidget& list, IconCache& icons, const std::vector<editor::WidgetTypeInfo>& types, const QString& needle);
	private:

		IconCache& icons_;
		std::vector<editor::WidgetTypeInfo> types_;
		std::function<void(const std::string&)> onChosen_;

		QLineEdit* search_ = nullptr;
		QListWidget* list_ = nullptr;

		AddWidgetPopup(IconCache& icons, std::vector<editor::WidgetTypeInfo> types, std::function<void(const std::string&)> onChosen, QWidget* parent);

		void fill();
		void selectNext(int step);
		void choose();
	public:
		// Shows the popup with its top left at `globalPosition`, kept on the screen. It deletes itself when it closes.
		static void open(QWidget* parent, IconCache& icons, std::vector<editor::WidgetTypeInfo> types, const QPoint& globalPosition, std::function<void(const std::string&)> onChosen);

		[[nodiscard]] bool eventFilter(QObject* watched, QEvent* event) override;
	};
}
