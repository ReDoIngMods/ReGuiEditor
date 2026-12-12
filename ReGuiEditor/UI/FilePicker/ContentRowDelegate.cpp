#include "ContentRowDelegate.hpp"

#include <UI/Widgets/Scale.hpp>
#include <UI/Widgets/Spacing.hpp>

#include <QtCore/QRect>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QFontMetrics>
#include <QtGui/QIcon>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPalette>
#include <QtWidgets/QApplication>
#include <QtWidgets/QStyle>

#include <algorithm>

void ui::ContentRowDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
	if (!index.data(ROLE_CONTENT_PATH).isValid()) {
		QStyledItemDelegate::paint(painter, option, index);
		return;
	}

	QStyleOptionViewItem opt = option;
	this->initStyleOption(&opt, index);
	const QString title = opt.text;
	const QIcon icon = opt.icon;
	opt.text.clear();
	opt.icon = QIcon();

	// The style draws the row background (hover, selection) from the style sheet.
	const QWidget* widget = opt.widget;
	(widget ? widget->style() : QApplication::style())->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

	const bool isSelected = opt.state & QStyle::State_Selected;
	const bool isMod = index.data(ROLE_SUBTITLE).isValid();

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing);
	painter->setRenderHint(QPainter::SmoothPixmapTransform);

	const QRect row = opt.rect.adjusted(SPACE_2, 0, -SPACE_2, 0);
	const QRect slot(row.left(), row.center().y() - px(THUMBNAIL_HEIGHT) / 2, px(THUMBNAIL_WIDTH), px(THUMBNAIL_HEIGHT));

	if (isMod) {
		QPainterPath clip;
		clip.addRoundedRect(slot, 3, 3);
		painter->setClipPath(clip);
		icon.paint(painter, slot);
		painter->setClipping(false);
		painter->setPen(QColor(255, 255, 255, 36));
		painter->setBrush(Qt::NoBrush);
		painter->drawRoundedRect(QRectF(slot).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
	} else {
		icon.paint(painter, QRect(row.left(), row.center().y() - px(DIRECTORY_ICON_SIZE) / 2, px(DIRECTORY_ICON_SIZE), px(DIRECTORY_ICON_SIZE)));
	}

	const int textLeft = (isMod ? slot.right() + 1 : row.left() + px(DIRECTORY_ICON_SIZE)) + SPACE_2;
	const int textWidth = std::max(0, row.right() - textLeft);

	QFont titleFont = opt.font;
	const QFontMetrics titleMetrics(titleFont);
	painter->setFont(titleFont);
	painter->setPen(opt.palette.color(isSelected ? QPalette::HighlightedText : QPalette::Text));

	const QString elided = titleMetrics.elidedText(title, Qt::ElideRight, textWidth);
	if (!isMod) {
		painter->drawText(QRect(textLeft, row.top(), textWidth, row.height()), Qt::AlignLeft | Qt::AlignVCenter, elided);
	} else {
		const int centerY = row.center().y();
		painter->drawText(QRect(textLeft, centerY - 16, textWidth, 16), Qt::AlignLeft | Qt::AlignBottom, elided);

		QFont subtitleFont = opt.font;
		subtitleFont.setPixelSize(px(11));
		painter->setFont(subtitleFont);
		const QFontMetrics subtitleMetrics(subtitleFont);

		const QString subtitle = index.data(ROLE_SUBTITLE).toString();
		const bool isOutdated = index.data(ROLE_OUTDATED).toBool();

		// The status is never cut off; the type gives up space for it.
		const QString status = isOutdated ? (subtitle.isEmpty() ? QStringLiteral("Outdated") : QStringLiteral("  \u00B7  Outdated")) : QString();
		const int statusWidth = subtitleMetrics.horizontalAdvance(status);

		int x = textLeft;
		if (!subtitle.isEmpty()) {
			painter->setPen(isSelected ? QColor(255, 255, 255, 190) : QColor(0x8B, 0x8F, 0x96));
			const QString text = subtitleMetrics.elidedText(subtitle, Qt::ElideRight, std::max(0, textWidth - statusWidth));
			painter->drawText(QRect(x, centerY, textWidth, 16), Qt::AlignLeft | Qt::AlignTop, text);
			x += subtitleMetrics.horizontalAdvance(text);
		}

		if (isOutdated) {
			painter->setPen(isSelected ? QColor(0xFF, 0xE1, 0xAE) : QColor(0xE6, 0xA3, 0x3D));
			painter->drawText(QRect(x, centerY, statusWidth + 2, 16), Qt::AlignLeft | Qt::AlignTop, status);
		}
	}

	painter->restore();
}

QSize ui::ContentRowDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
	if (!index.data(ROLE_CONTENT_PATH).isValid())
		return QStyledItemDelegate::sizeHint(option, index);

	return QSize(0, index.data(ROLE_SUBTITLE).isValid() ? px(MOD_ROW_HEIGHT) : px(DIRECTORY_ROW_HEIGHT));
}
