#pragma once
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtGui/QColor>
#include <QtWidgets/QStyledItemDelegate>

#include <array>
#include <string>

namespace ui {
	class IconCache;
}

namespace ui {
	class TreeRowDelegate : public QStyledItemDelegate {
		static constexpr int ROW_HEIGHT = CONTROL_HEIGHT + SPACE_1;
		static constexpr int GLYPH_SIZE = 16;
		static constexpr int GLYPH_GAP = SPACE_2;
		static constexpr int LEFT_PADDING = SPACE_1;

		static const QColor TEXT_COLOR;
		static const std::array<QColor, 7> GLYPH_PALETTE;

		IconCache& icons_;

	public:
		// The colour and the picture of a widget type, by its display name. The add menus use them too.
		[[nodiscard]] static QColor glyphColor(const QString& type);
		[[nodiscard]] static std::string glyphPath(const QString& type);

		TreeRowDelegate(IconCache& icons, QObject* parent) : QStyledItemDelegate(parent), icons_(icons) {}

		void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;

		// Renaming: the field sits where the name is drawn, after the picture.
		[[nodiscard]] QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
		void setEditorData(QWidget* editor, const QModelIndex& index) const override;
		void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override;
		void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
		[[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
	};
}
