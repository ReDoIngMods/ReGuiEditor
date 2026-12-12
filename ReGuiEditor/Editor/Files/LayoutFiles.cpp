#include "LayoutFiles.hpp"

#include <Editor/Document/Document.hpp>

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Base/Text/PathFormatter.hpp> // VCIC-Excluded

#include <Platform/FileSystem/FileSystem.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <optional>
#include <string>

std::optional<editor::LayoutFormat> editor::LayoutFiles::getFormat(const std::filesystem::path& path) {
	std::string extension = path.extension().string();
	std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character) -> char { return static_cast<char>(std::tolower(character)); });

	for (const editor::LayoutFormat format : { editor::LayoutFormat::Relayout, editor::LayoutFormat::JsonGui, editor::LayoutFormat::GuiInterface }) {
		if (extension == editor::LayoutFiles::getExtension(format))
			return format;
	}

	return std::nullopt;
}

const char* editor::LayoutFiles::getExtension(editor::LayoutFormat format) {
	switch (format) {
	case editor::LayoutFormat::JsonGui: return ".gui";
	case editor::LayoutFormat::GuiInterface: return ".layout";
	default: return ".relayout";
	}
}

const char* editor::LayoutFiles::getName(editor::LayoutFormat format) {
	switch (format) {
	case editor::LayoutFormat::JsonGui: return "jsongui";
	case editor::LayoutFormat::GuiInterface: return "guiinterface";
	default: return "relayout";
	}
}

bool editor::LayoutFiles::canWrite(const std::filesystem::path& path) {
	return !platform::FileSystem::isGameDirectory(path);
}

bool editor::LayoutFiles::open(const std::filesystem::path& path, std::string& error) {
	if (this->document_.loadLayout(path))
		return true;

	error = "The layout could not be loaded. The Output panel has the reason.";
	return false;
}

bool editor::LayoutFiles::save(const std::filesystem::path& target, std::string& error) {
	const std::optional<editor::LayoutFormat> format = editor::LayoutFiles::getFormat(target);
	if (!format) {
		error = "Layouts are saved as .relayout, .gui or .layout files.";
		return false;
	}

	if (!this->document_.saveLayout(target, editor::LayoutFiles::getName(*format), error))
		return false;

	LOG_INFO(CATEGORY_LAYOUT, "Saved the layout to {}", target);
	return true;
}

bool editor::LayoutFiles::exportLayout(editor::LayoutFormat format, const std::filesystem::path& target, std::string& error) {
	if (!this->document_.exportLayout(target, editor::LayoutFiles::getName(format), error))
		return false;

	LOG_INFO(CATEGORY_LAYOUT, "Exported the layout to {}", target);
	return true;
}
