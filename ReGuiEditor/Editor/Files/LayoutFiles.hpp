#pragma once
#include <filesystem>
#include <optional>
#include <string>

namespace editor {
	class Document;

	enum class LayoutFormat {
		Relayout,
		JsonGui,
		GuiInterface
	};

	// Opens, saves and exports the layout of the document. The Lua Loader does the reading, the converting and the writing.
	class LayoutFiles final {
		Document& document_;
	public:
		explicit LayoutFiles(Document& document) : document_(document) {}

		// The format a file is written in, from its ending; empty for an ending that is none of them.
		[[nodiscard]] static std::optional<LayoutFormat> getFormat(const std::filesystem::path& path);
		[[nodiscard]] static const char* getExtension(LayoutFormat format);

		// The name the Lua Loader knows the format by.
		[[nodiscard]] static const char* getName(LayoutFormat format);

		// The game's own files cannot be written.
		[[nodiscard]] static bool canWrite(const std::filesystem::path& path);

		[[nodiscard]] bool open(const std::filesystem::path& path, std::string& error);
		[[nodiscard]] bool save(const std::filesystem::path& target, std::string& error);
		[[nodiscard]] bool exportLayout(LayoutFormat format, const std::filesystem::path& target, std::string& error);
	};
}
