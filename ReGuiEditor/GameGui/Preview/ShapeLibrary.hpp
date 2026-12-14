#pragma once
#include <Base/Json/JSONValue.hpp>

#include <array>
#include <optional>
#include <string>
#include <unordered_map>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	// What a blueprint needs of a shape of the game: how big it is, in cells, and what colour it is when its blueprint does not say.
	struct ShapeInfo {
		std::array<float, 3> size = { 1.0f, 1.0f, 1.0f };
		std::array<float, 3> color = { 0.6f, 0.6f, 0.6f };
		bool isBlock = false;

		// How a part is drawn: the path of a renderable file, or its content. Empty for a block.
		base::JSONValue renderable;

		// The picture of a block, which repeats every `tiling` cells. Empty for a part.
		std::string texture;
		std::string normalMap;
		float tiling = 1.0f;
	};

	// The shapes that the shape sets of the game list: its blocks and its parts. A part is a box of its size, and has the renderable that draws it.
	class ShapeLibrary final {
		platform::FileSystem& fileSystem_;

		bool hasLoaded_ = false;
		std::unordered_map<std::string, ShapeInfo> shapes_;

		void load();
		void loadFile(const std::string& path);
	public:
		explicit ShapeLibrary(platform::FileSystem& fileSystem) : fileSystem_(fileSystem) {}

		// `uuid` is the written form, in lower case.
		[[nodiscard]] std::optional<ShapeInfo> find(const std::string& uuid);
	};
}
