#include "JsonGuiLayout.hpp"

#include <MyGui/MyGUI_ScrollView.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <string>
#include <string_view>
#include <vector>


struct AnchorName {
	std::string_view name;
	gamegui::JsonGui::Anchor anchor;
};

constexpr auto ANCHOR_NAMES = std::to_array<AnchorName>({
	{"top left",      gamegui::JsonGui::Anchor::TopLeft     },
	{"top center",    gamegui::JsonGui::Anchor::TopCenter   },
	{"top right",     gamegui::JsonGui::Anchor::TopRight    },
	{"left center",   gamegui::JsonGui::Anchor::LeftCenter  },
	{"center",        gamegui::JsonGui::Anchor::Center      },
	{"right center",  gamegui::JsonGui::Anchor::RightCenter },
	{"bottom left",   gamegui::JsonGui::Anchor::BottomLeft  },
	{"bottom center", gamegui::JsonGui::Anchor::BottomCenter},
	{"bottom right",  gamegui::JsonGui::Anchor::BottomRight }
});

gamegui::JsonGui::LayoutRule gamegui::JsonGui::toLayoutRule(std::string_view value) {
	if (value == "Horizontal")
		return gamegui::JsonGui::LayoutRule::Horizontal;
	if (value == "Vertical")
		return gamegui::JsonGui::LayoutRule::Vertical;
	if (value == "Grid")
		return gamegui::JsonGui::LayoutRule::Grid;
	if (value == "Center")
		return gamegui::JsonGui::LayoutRule::Center;
	if (value == "HorizontalRight")
		return gamegui::JsonGui::LayoutRule::HorizontalRight;

	return gamegui::JsonGui::LayoutRule::Absolute;
}

std::optional<gamegui::JsonGui::CrossAlign> gamegui::JsonGui::toCrossAlign(std::string_view value) {
	if (value == "Top")
		return gamegui::JsonGui::CrossAlign::Top;
	if (value == "Left")
		return gamegui::JsonGui::CrossAlign::Left;
	if (value == "Right")
		return gamegui::JsonGui::CrossAlign::Right;
	if (value == "Bottom")
		return gamegui::JsonGui::CrossAlign::Bottom;
	if (value == "Stretch")
		return gamegui::JsonGui::CrossAlign::Stretch;
	if (value == "Centered")
		return gamegui::JsonGui::CrossAlign::Centered;

	return std::nullopt;
}

std::optional<gamegui::JsonGui::Anchor> gamegui::JsonGui::toAnchor(std::string_view value) {
	std::string lower(value);
	std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char character) -> char { return static_cast<char>(std::tolower(character)); });

	for (const AnchorName& entry : ANCHOR_NAMES) {
		if (entry.name == lower)
			return entry.anchor;
	}

	return std::nullopt;
}

void gamegui::JsonGui::applyAnchor(MyGUI::Widget* widget, gamegui::JsonGui::Anchor anchor, const MyGUI::IntSize& screenSize, const MyGUI::IntPoint& offset) {
	using enum gamegui::JsonGui::Anchor;

	const bool left = anchor == TopLeft || anchor == LeftCenter || anchor == BottomLeft;
	const bool right = anchor == TopRight || anchor == RightCenter || anchor == BottomRight;
	const bool top = anchor == TopLeft || anchor == TopCenter || anchor == TopRight;
	const bool bottom = anchor == BottomLeft || anchor == BottomCenter || anchor == BottomRight;

	const MyGUI::IntSize size = widget->getSize();
	const int baseX = left ? 0 : (right ? screenSize.width - size.width : (screenSize.width - size.width) / 2);
	const int baseY = top ? 0 : (bottom ? screenSize.height - size.height : (screenSize.height - size.height) / 2);

	widget->setPosition(baseX + offset.left, baseY + offset.top);
}

// The position of a child across the layout. Which of Top/Left and Right/Bottom a layout uses does not matter: both mean the start and the end.
[[nodiscard]] static int placeAcross(gamegui::JsonGui::CrossAlign align, int parentExtent, int extent) {
	using enum gamegui::JsonGui::CrossAlign;

	switch (align) {
	case Right:
	case Bottom:
		return parentExtent - extent;
	case Centered:
		return (parentExtent - extent) / 2;
	default:
		return 0;
	}
}

void gamegui::JsonGui::applyLayout(MyGUI::Widget* parent, gamegui::JsonGui::LayoutRule rule, const std::vector<gamegui::JsonGui::FlowItem>& items, const MyGUI::IntSize& gridItemSize, const MyGUI::IntPoint& gridScrollOffset) {
	if (rule == gamegui::JsonGui::LayoutRule::Absolute || items.empty())
		return;

	const MyGUI::IntSize parentSize = parent->getClientCoord().size();
	int cursor = rule == gamegui::JsonGui::LayoutRule::HorizontalRight ? parentSize.width : 0;

	const int columns = std::max(1, gridItemSize.width > 0 ? parentSize.width / gridItemSize.width : 1);
	int contentHeight = 0;
	int index = 0;

	for (const gamegui::JsonGui::FlowItem& item : items) {
		MyGUI::Widget* widget = item.widget;
		const MyGUI::IntPoint offset = item.offset;
		const bool isHorizontalFlow = rule == gamegui::JsonGui::LayoutRule::Horizontal || rule == gamegui::JsonGui::LayoutRule::HorizontalRight;

		if (rule == gamegui::JsonGui::LayoutRule::Grid)
			widget->setSize(gridItemSize);
		else if (rule == gamegui::JsonGui::LayoutRule::Vertical && item.verticalAlign == gamegui::JsonGui::CrossAlign::Stretch)
			widget->setSize(parentSize.width, widget->getHeight());
		else if (isHorizontalFlow && item.horizontalAlign == gamegui::JsonGui::CrossAlign::Stretch)
			widget->setSize(widget->getWidth(), parentSize.height);

		const MyGUI::IntSize size = widget->getSize();

		MyGUI::IntPoint position;
		switch (rule) {
		case gamegui::JsonGui::LayoutRule::Vertical:
			position = { placeAcross(item.verticalAlign, parentSize.width, size.width), cursor + offset.top };
			cursor = position.top + size.height;
			break;
		case gamegui::JsonGui::LayoutRule::Horizontal:
			position = { cursor + offset.left, placeAcross(item.horizontalAlign, parentSize.height, size.height) };
			cursor = position.left + size.width;
			break;
		case gamegui::JsonGui::LayoutRule::HorizontalRight:
			position = { cursor - size.width - offset.left, placeAcross(item.horizontalAlign, parentSize.height, size.height) };
			cursor = position.left;
			break;
		case gamegui::JsonGui::LayoutRule::Center:
			position = { (parentSize.width - size.width) / 2 + offset.left, (parentSize.height - size.height) / 2 + offset.top };
			break;
		case gamegui::JsonGui::LayoutRule::Grid:
			// The cells decide; the children's own positions and sizes do not count.
			position = { (index % columns) * gridItemSize.width + gridScrollOffset.left, (index / columns) * gridItemSize.height + gridScrollOffset.top };
			break;
		default:
			break;
		}

		widget->setPosition(position);
		contentHeight = std::max(contentHeight, position.top + size.height);
		++index;
	}

	if (rule == gamegui::JsonGui::LayoutRule::Horizontal && cursor > parentSize.width)
		parent->setSize(parent->getWidth() + cursor - parentSize.width, parent->getHeight());

	if (MyGUI::ScrollView* scrollView = parent->castType<MyGUI::ScrollView>(false))
		scrollView->setCanvasSize(parentSize.width, contentHeight);
}
