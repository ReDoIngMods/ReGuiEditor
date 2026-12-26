#include <QtWidgets/QLineEdit>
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

// The pictures are Lucide icons (ISC), named after the widgets they stand for.
std::string ui::TreeRowDelegate::glyphPath(const QString& type) {
	QString compact = type.toLower();
	compact.remove(' ');

	const char* name = "box";
	if (compact.contains("uilistlayout"))
		name = "layout-list";
	else if (compact.contains("uigridlayout"))
		name = "layout-grid";
	else if (compact.contains("uipagelayout"))
		name = "gallery-horizontal";
	else if (compact.contains("uitablelayout"))
		name = "table";
	else if (compact.contains("uipadding"))
		name = "square-dashed";
	else if (compact.contains("uimargin"))
		name = "scan";
	else if (compact.contains("uiaspectratio"))
		name = "ratio";
	else if (compact.contains("uisizeconstraint"))
		name = "scaling";
	else if (compact.contains("uiflexitem"))
		name = "columns-3";
	else if (compact.contains("scroll"))
		name = "scroll-text";
	else if (compact.contains("slider"))
		name = "sliders-horizontal";
	else if (compact.contains("progress"))
		name = "gauge";
	else if (compact.contains("effect"))
		name = "sparkles";
	else if (compact.contains("preview"))
		name = "cuboid";
	else if (compact.contains("container"))
		name = "package";
	else if (compact.contains("hypertext"))
		name = "text-quote";
	else if (compact.contains("window"))
		name = "app-window";
	else if (compact.contains("textbox") || compact.contains("edit") || compact.contains("input"))
		name = "text-cursor-input";
	else if (compact.contains("button"))
		name = "mouse-pointer-click";
	else if (compact.contains("video"))
		name = "film";
	else if (compact.contains("image") || compact.contains("icon"))
		name = "image";
	else if (compact.contains("text") || compact.contains("label"))
		name = "type";
	else if (compact.contains("frame") || compact.contains("panel"))
		name = "square";

	return std::string("$RGE_DATA/Icons/lucide/") + name + ".svg";
}

QSize ui::TreeRowDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
	QSize size = QStyledItemDelegate::sizeHint(option, index);
	size.setHeight(px(ROW_HEIGHT));
	return size;
}

QWidget* ui::TreeRowDelegate::createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex&) const {
	auto* edit = new QLineEdit(parent);
	edit->setObjectName("PropertyInput");
	return edit;
}

void ui::TreeRowDelegate::setEditorData(QWidget* editor, const QModelIndex& index) const {
	auto* edit = static_cast<QLineEdit*>(editor);
	edit->setText(index.data(LayoutTreeModel::NAME_ROLE).toString());
	edit->selectAll();
}

void ui::TreeRowDelegate::setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const {
	model->setData(index, static_cast<QLineEdit*>(editor)->text(), Qt::EditRole);
}

void ui::TreeRowDelegate::updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex&) const {
	const int left = option.rect.left() + LEFT_PADDING + GLYPH_SIZE + GLYPH_GAP - 1;
	editor->setGeometry(QRect(left, option.rect.top(), qMax(0, option.rect.right() - left), option.rect.height()));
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
		const QIcon icon = this->icons_.icon(glyphPath(type), GLYPH_SIZE, glyphColor(type));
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
