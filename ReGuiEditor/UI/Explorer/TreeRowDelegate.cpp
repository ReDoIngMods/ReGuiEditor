#include "TreeRowDelegate.hpp"

#include "LayoutTreeModel.hpp"

#include <UI/Widgets/IconCache.hpp>
#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtGui/QColor>
#include <QtGui/QFontMetrics>
#include <QtGui/QIcon>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QStyle>

#include <cstdint>
#include <string>

const QColor ui::TreeRowDelegate::TEXT_COLOR(0xE3, 0xE5, 0xE8);

const std::array<QColor, 7> ui::TreeRowDelegate::GLYPH_PALETTE = {
	QColor(0x6C, 0xA6, 0xFF),
	QColor(0x5C, 0xB8, 0x5C),
	QColor(0xE8, 0xA3, 0x3D),
	QColor(0xA6, 0x6B, 0xE8),
	QColor(0x3C, 0xC8, 0xB4),
	QColor(0xE8, 0x5C, 0x5C),
	QColor(0xE6, 0xD3, 0x4D),
};

// FNV-1a over the UTF-16 units: stable across runs, unlike qHash.
QColor ui::TreeRowDelegate::glyphColor(const QString& type) {
	uint32_t hash = 2166136261u;
	for (const QChar c : type) {
		hash ^= c.unicode();
		hash *= 16777619u;
	}
	return GLYPH_PALETTE[hash % GLYPH_PALETTE.size()];
}

const char* ui::TreeRowDelegate::glyphIconName(const QString& type) {
	const QString t = type.toLower();
	QString compact = t;
	compact.remove(' ');
	if (compact.contains("uilistlayout"))
		return "ui-list";
	if (compact.contains("uigridlayout"))
		return "grid";
	if (compact.contains("uipagelayout"))
		return "ui-page";
	if (compact.contains("uitablelayout"))
		return "ui-table";
	if (compact.contains("uipadding"))
		return "ui-padding";
	if (compact.contains("uimargin"))
		return "ui-margin";
	if (compact.contains("uiaspectratio"))
		return "ui-aspect";
	if (compact.contains("uisizeconstraint"))
		return "ui-size";
	if (compact.contains("uiflexitem"))
		return "ui-flex";
	if (t.contains("scroll"))
		return "scroll";
	if (t.contains("textbox") || t.contains("edit") || t.contains("input"))
		return "textbox";
	if (t.contains("button"))
		return "button";
	if (t.contains("image") || t.contains("icon"))
		return "image";
	if (t.contains("text") || t.contains("label"))
		return "text";
	if (t.contains("frame") || t.contains("panel"))
		return "frame";
	return "box";
}

QSize ui::TreeRowDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
	QSize size = QStyledItemDelegate::sizeHint(option, index);
	size.setHeight(px(ROW_HEIGHT));
	return size;
}

void ui::TreeRowDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
	QStyleOptionViewItem item = option;
	this->initStyleOption(&item, index);

	const bool isSelected = (option.state & QStyle::State_Selected) != 0;

	// The row background (hover, selection) comes from the style sheet.
	const QString text = item.text;
	item.text.clear();
	item.icon = QIcon();
	(option.widget ? option.widget->style() : QApplication::style())->drawControl(QStyle::CE_ItemViewItem, &item, painter, option.widget);

	painter->save();
	painter->setClipRect(option.rect);

	const QString type = index.data(LayoutTreeModel::TYPE_ROLE).toString();

	int textLeft = option.rect.left() + LEFT_PADDING;
	if (!type.isEmpty()) {
		const QRect glyph(textLeft, option.rect.top() + (option.rect.height() - GLYPH_SIZE) / 2, GLYPH_SIZE, GLYPH_SIZE);
		const std::string path = std::string("$RGE_DATA/Icons/fluent/") + glyphIconName(type) + ".svg";
		const QIcon icon = this->icons_.icon(path, GLYPH_SIZE, glyphColor(type));
		icon.paint(painter, glyph);
		textLeft += GLYPH_SIZE + GLYPH_GAP;
	}

	const QFontMetrics metrics(item.font);
	const int right = option.rect.right() - SPACE_2;
	painter->setFont(item.font);
	painter->setPen(isSelected ? Qt::white : TEXT_COLOR);
	const QRect nameRect(textLeft, option.rect.top(), qMax(0, right - textLeft), option.rect.height());
	painter->drawText(nameRect, Qt::AlignVCenter | Qt::AlignLeft, metrics.elidedText(text, Qt::ElideRight, nameRect.width()));

	painter->restore();
}
