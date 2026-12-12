#pragma once
#include <UI/Widgets/Spacing.hpp>

#include <QtWidgets/QStyledItemDelegate>

namespace ui {
	// Draws a content root (game directory or mod): a thumbnail slot, the name and, for mods, a second line with the type and status.
	class ContentRowDelegate final : public QStyledItemDelegate {
	public:
		static constexpr int ROLE_CONTENT_PATH = Qt::UserRole;
		static constexpr int ROLE_SUBTITLE = Qt::UserRole + 2;
		static constexpr int ROLE_OUTDATED = Qt::UserRole + 3;

		static constexpr int THUMBNAIL_WIDTH = 48;
		static constexpr int THUMBNAIL_HEIGHT = 28;
		static constexpr int DIRECTORY_ICON_SIZE = 20;
		static constexpr int DIRECTORY_ROW_HEIGHT = 28;
		static constexpr int MOD_ROW_HEIGHT = THUMBNAIL_HEIGHT + 2 * SPACE_2;

		using QStyledItemDelegate::QStyledItemDelegate;

		void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
		[[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
	};
}
