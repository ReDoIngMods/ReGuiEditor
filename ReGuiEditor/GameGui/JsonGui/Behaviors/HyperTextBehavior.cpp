#include "HyperTextBehavior.hpp"

#include "../JsonGuiInstance.hpp"
#include "../JsonGuiParsing.hpp"

#include <Base/Uuid/Uuid.hpp>

#include <MyGui/MyGUI_Align.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_ImageBox.h>
#include <MyGui/MyGUI_ResourceImageSet.h>
#include <MyGui/MyGUI_ResourceManager.h>
#include <MyGui/MyGUI_TextBox.h>
#include <MyGui/MyGUI_Types.h>
#include <MyGui/MyGUI_Widget.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>


constexpr auto CONSUMED_KEYS = std::to_array<std::string_view>({
	"Caption", "FontName", "FontHeight", "TextColour", "TextShadow", "TextShadowColour", "CenterContent", "WordWrap"
});

constexpr std::string_view DEFAULT_COLOR = "1 1 1 1";

[[nodiscard]] static std::string toLower(std::string_view text) {
	std::string lower(text);
	std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char character) -> char { return static_cast<char>(std::tolower(character)); });
	return lower;
}

[[nodiscard]] static bool isTrue(std::string_view value) {
	return toLower(value) == "true";
}

// The attributes of a tag: `name=value`, the value quoted or ended by a space.
[[nodiscard]] static std::vector<std::pair<std::string, std::string>> parseAttributes(std::string_view tag) {
	std::vector<std::pair<std::string, std::string>> attributes;

	size_t position = 0;
	while (position < tag.size()) {
		while (position < tag.size() && std::isspace(static_cast<unsigned char>(tag[position])))
			++position;

		const size_t equals = tag.find('=', position);
		if (equals == std::string_view::npos)
			break;

		std::string name = toLower(tag.substr(position, equals - position));
		while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back())))
			name.pop_back();

		position = equals + 1;

		std::string value;
		if (position < tag.size() && (tag[position] == '"' || tag[position] == '\'')) {
			const char quote = tag[position];
			const size_t end = tag.find(quote, position + 1);
			value = std::string(tag.substr(position + 1, end == std::string_view::npos ? std::string_view::npos : end - position - 1));
			position = end == std::string_view::npos ? tag.size() : end + 1;
		} else {
			const size_t end = tag.find_first_of(" \t\n", position);
			value = std::string(tag.substr(position, end == std::string_view::npos ? std::string_view::npos : end - position));
			position = end == std::string_view::npos ? tag.size() : end;
		}

		attributes.emplace_back(std::move(name), std::move(value));
	}

	return attributes;
}

std::vector<gamegui::HyperTextBehavior::Segment> gamegui::HyperTextBehavior::parse(std::string_view caption, const Style& base) {
	std::vector<Segment> segments;
	std::vector<Style> styles{ base };
	std::string text;

	const auto flush = [&]() -> void {
		if (text.empty())
			return;

		Segment segment;
		segment.text = std::move(text);
		segment.style = styles.back();
		segments.push_back(std::move(segment));
		text.clear();
	};

	size_t position = 0;
	while (position < caption.size()) {
		const size_t open = caption.find('<', position);
		if (open == std::string_view::npos) {
			text.append(caption.substr(position));
			break;
		}

		text.append(caption.substr(position, open - position));

		const size_t close = caption.find('>', open);
		if (close == std::string_view::npos) {
			text.append(caption.substr(open));
			break;
		}

		const std::string_view tag = caption.substr(open + 1, close - open - 1);
		const std::string lower = toLower(tag);

		if (lower == "/p") {
			flush();
			if (styles.size() > 1)
				styles.pop_back();

			position = close + 1;
		} else if (lower.starts_with("p ") || lower == "p") {
			flush();

			Style style = styles.back();
			for (const auto& [name, value] : parseAttributes(tag.substr(1))) {
				if (name == "color")
					style.color = value;
				else if (name == "textshadow")
					style.hasShadow = isTrue(value);
			}

			styles.push_back(style);
			position = close + 1;
		} else if (lower.starts_with("img")) {
			flush();

			Segment image;
			image.isImage = true;
			image.style = styles.back();
			for (const auto& [name, value] : parseAttributes(tag.substr(3))) {
				if (name == "width")
					image.width = std::atoi(value.c_str());
				else if (name == "height")
					image.height = std::atoi(value.c_str());
				else if (name == "bg")
					image.background = value;
			}

			const size_t end = toLower(caption).find("</img>", close);
			image.text = std::string(caption.substr(close + 1, end == std::string_view::npos ? std::string_view::npos : end - close - 1));
			segments.push_back(std::move(image));

			position = end == std::string_view::npos ? caption.size() : end + 6;
		} else {
			// Not a tag of ours: the bracket is text.
			text.push_back('<');
			position = open + 1;
		}
	}

	flush();
	return segments;
}

MyGUI::Widget* gamegui::HyperTextBehavior::createText(const std::string& text, const Style& style, const base::JSONValue& node, int& width, int& height) {
	MyGUI::Widget* part = this->widget_->createWidgetT("TextBox", "TextBox", MyGUI::IntCoord(0, 0, 10, 10), MyGUI::Align::Default);
	part->setNeedMouseFocus(false);
	part->setNeedKeyFocus(false);

	if (const std::string font = gamegui::JsonGui::getString(node, "FontName"); !font.empty())
		part->setProperty("FontName", font);

	std::string propertyValue;
	if (gamegui::JsonGui::toPropertyValue(gamegui::JsonGui::getValue(node, "FontHeight"), propertyValue) && !propertyValue.empty())
		part->setProperty("FontHeight", propertyValue);

	part->setProperty("TextColour", style.color.empty() ? std::string(DEFAULT_COLOR) : style.color);
	part->setProperty("TextShadow", style.hasShadow ? "true" : "false");
	if (gamegui::JsonGui::toPropertyValue(gamegui::JsonGui::getValue(node, "TextShadowColour"), propertyValue) && !propertyValue.empty())
		part->setProperty("TextShadowColour", propertyValue);

	part->setProperty("Caption", text);

	const MyGUI::IntSize size = part->castType<MyGUI::TextBox>()->getTextSize();
	width = size.width;
	height = size.height;
	part->setSize(width, height);
	return part;
}

MyGUI::Widget* gamegui::HyperTextBehavior::createImage(const Segment& segment, int& width, int& height) {
	width = this->gui_.toPixels(static_cast<float>(segment.width));
	height = this->gui_.toPixels(static_cast<float>(segment.height));

	MyGUI::Widget* part = this->widget_->createWidgetT("Widget", "PanelEmpty", MyGUI::IntCoord(0, 0, width, height), MyGUI::Align::Default);
	part->setNeedMouseFocus(false);
	part->setNeedKeyFocus(false);

	const auto addImage = [&](const std::string& name) -> void {
		MyGUI::Widget* image = part->createWidgetT("ImageBox", "ImageBox", MyGUI::IntCoord(0, 0, width, height), MyGUI::Align::Stretch);
		image->setNeedMouseFocus(false);
		image->castType<MyGUI::ImageBox>()->setImageTexture(name);
	};

	if (!segment.background.empty())
		addImage(segment.background);

	if (!segment.text.empty())
		addImage(segment.text);

	return part;
}

void gamegui::HyperTextBehavior::clear() {
	for (MyGUI::Widget* part : this->parts_)
		MyGUI::Gui::getInstance().destroyWidget(part);

	this->parts_.clear();
}

bool gamegui::HyperTextBehavior::consumes(std::string_view key) const {
	return std::find(CONSUMED_KEYS.begin(), CONSUMED_KEYS.end(), key) != CONSUMED_KEYS.end();
}

void gamegui::HyperTextBehavior::update(const base::JSONValue& node, bool force) {
	// What the layout of the text depends on: the node's own keys and the size it has.
	std::string signature;
	for (const std::string_view key : CONSUMED_KEYS) {
		std::string value;
		if (gamegui::JsonGui::toPropertyValue(gamegui::JsonGui::getValue(node, std::string(key)), value))
			signature.append(key).append("=").append(value).append("\n");
	}

	const MyGUI::IntSize size = this->widget_->getSize();
	signature.append(std::to_string(size.width)).append("x").append(std::to_string(size.height));

	const size_t hash = std::hash<std::string>()(signature);
	if (this->hasBuilt_ && hash == this->builtHash_ && !force)
		return;

	this->hasBuilt_ = true;
	this->builtHash_ = hash;
	this->clear();

	Style base;
	base.color = gamegui::JsonGui::getString(node, "TextColour");
	base.hasShadow = gamegui::JsonGui::getBool(node, "TextShadow");

	const std::vector<Segment> segments = parse(gamegui::JsonGui::getString(node, "Caption"), base);

	// The pieces in the order they are shown; a box splits text into words so that a line can end between them.
	std::vector<Part> pieces;
	for (const Segment& segment : segments) {
		if (segment.isImage) {
			Part part;
			part.widget = this->createImage(segment, part.width, part.height);
			pieces.push_back(part);
			this->parts_.push_back(part.widget);
			continue;
		}

		if (!this->isBox_) {
			Part part;
			part.widget = this->createText(segment.text, segment.style, node, part.width, part.height);
			pieces.push_back(part);
			this->parts_.push_back(part.widget);
			continue;
		}

		size_t position = 0;
		while (position < segment.text.size()) {
			if (segment.text[position] == '\n') {
				Part lineBreak;
				lineBreak.isLineBreak = true;
				pieces.push_back(lineBreak);
				++position;
				continue;
			}

			size_t end = segment.text.find_first_of(" \n", position);
			end = end == std::string::npos ? segment.text.size() : end;

			// The spaces that follow belong to the word, so that they take up room.
			size_t spaces = end;
			while (spaces < segment.text.size() && segment.text[spaces] == ' ')
				++spaces;

			Part part;
			const std::string word = segment.text.substr(position, end - position);
			part.widget = this->createText(word, segment.style, node, part.width, part.height);
			part.width += static_cast<int>(spaces - end) * std::max(part.height / 3, 1);
			pieces.push_back(part);
			this->parts_.push_back(part.widget);

			position = spaces;
		}
	}

	// Into lines: a line is as wide as the widget at most, and as high as its highest piece.
	const int widgetWidth = size.width;
	const int widgetHeight = size.height;
	const bool centers = gamegui::JsonGui::getBool(node, "CenterContent", !this->isBox_);

	std::vector<std::vector<Part>> lines(1);
	int lineWidth = 0;
	for (const Part& piece : pieces) {
		if (piece.isLineBreak || (this->isBox_ && lineWidth > 0 && lineWidth + piece.width > widgetWidth)) {
			lines.emplace_back();
			lineWidth = 0;
			if (piece.isLineBreak)
				continue;
		}

		lines.back().push_back(piece);
		lineWidth += piece.width;
	}

	int totalHeight = 0;
	for (const std::vector<Part>& line : lines) {
		int highest = 0;
		for (const Part& piece : line)
			highest = std::max(highest, piece.height);

		totalHeight += highest;
	}

	int top = this->isBox_ ? 0 : (widgetHeight - totalHeight) / 2;
	for (const std::vector<Part>& line : lines) {
		int width = 0;
		int highest = 0;
		for (const Part& piece : line) {
			width += piece.width;
			highest = std::max(highest, piece.height);
		}

		int left = centers ? (widgetWidth - width) / 2 : 0;
		for (const Part& piece : line) {
			piece.widget->setPosition(left, top + (highest - piece.height) / 2);
			left += piece.width;
		}

		top += highest;
	}
}
