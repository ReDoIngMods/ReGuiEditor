#include "ShapeLibrary.hpp"

#include <Platform/FileSystem/FileSystem.hpp>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

constexpr const char* SHAPE_SET_DIRECTORIES[] = {
	"$GAME_DATA/Objects/Database/ShapeSets",
	"$SURVIVAL_DATA/Objects/Database/ShapeSets",
	"$CHALLENGE_DATA/Objects/Database/ShapeSets"
};

[[nodiscard]] static const base::JSONValue& member(const base::JSONValue& object, const char* key) {
	static const base::JSONValue none;
	if (!object.isType(base::JSONType::Object))
		return none;

	const std::unordered_map<std::string, base::JSONValue>& values = object.as<base::JSONObject>().getValues();
	const auto found = values.find(key);
	return found == values.end() ? none : found->second;
}

[[nodiscard]] static float number(const base::JSONValue& value, float fallback) {
	double result = 0.0;
	return value.get<double>(result) ? static_cast<float>(result) : fallback;
}

[[nodiscard]] static bool readCells(const base::JSONValue& value, std::array<float, 3>& output) {
	if (!value.isType(base::JSONType::Object))
		return false;

	output = { number(member(value, "x"), 1.0f), number(member(value, "y"), 1.0f), number(member(value, "z"), 1.0f) };
	return true;
}

// The size of a part, whichever way its file gives it.
[[nodiscard]] static std::array<float, 3> readPartSize(const base::JSONValue& part) {
	std::array<float, 3> size = { 1.0f, 1.0f, 1.0f };
	if (readCells(member(part, "box"), size) || readCells(member(part, "hull"), size))
		return size;

	const base::JSONValue& cylinder = member(part, "cylinder");
	if (cylinder.isType(base::JSONType::Object)) {
		const float diameter = number(member(cylinder, "diameter"), 1.0f);
		const float depth = number(member(cylinder, "depth"), 1.0f);
		const base::JSONValue& axis = member(cylinder, "axis");
		const std::string axisName = axis.isType(base::JSONType::String) ? axis.as<std::string>() : std::string("Z");

		if (axisName == "X")
			return { depth, diameter, diameter };

		if (axisName == "Y")
			return { diameter, depth, diameter };

		return { diameter, diameter, depth };
	}

	const base::JSONValue& sphere = member(part, "sphere");
	if (sphere.isType(base::JSONType::Object)) {
		const float diameter = number(member(sphere, "diameter"), 1.0f);
		return { diameter, diameter, diameter };
	}

	return size;
}

[[nodiscard]] static std::array<float, 3> readColor(const base::JSONValue& value, std::array<float, 3> fallback) {
	if (!value.isType(base::JSONType::String) || value.as<std::string>().size() < 6)
		return fallback;

	const std::string& text = value.as<std::string>();
	std::array<float, 3> color{};
	for (size_t channel = 0; channel < 3; ++channel) {
		const std::string pair = text.substr(channel * 2, 2);
		if (!std::all_of(pair.begin(), pair.end(), [](unsigned char character) -> bool { return std::isxdigit(character) != 0; }))
			return fallback;

		color[channel] = static_cast<float>(std::stoi(pair, nullptr, 16)) / 255.0f;
	}

	return color;
}

void gamegui::ShapeLibrary::loadFile(const std::string& path) {
	base::JSONValue document;
	if (!this->fileSystem_.readJsonFile(path, document))
		return;

	for (const char* list : { "blockList", "partList" }) {
		const base::JSONValue& shapes = member(document, list);
		if (!shapes.isType(base::JSONType::Array))
			continue;

		const bool isBlock = std::string(list) == "blockList";
		for (const base::JSONValue& shape : shapes.as<base::JSONArray>()) {
			const base::JSONValue& uuid = member(shape, "uuid");
			if (!uuid.isType(base::JSONType::String))
				continue;

			ShapeInfo info;
			info.isBlock = isBlock;
			info.color = readColor(member(shape, "color"), info.color);

			// A block is as big as the blueprint says.
			if (isBlock) {
				if (const base::JSONValue& picture = member(shape, "dif"); picture.isType(base::JSONType::String))
					info.texture = picture.as<std::string>();

				if (const base::JSONValue& normal = member(shape, "nor"); normal.isType(base::JSONType::String))
					info.normalMap = normal.as<std::string>();

				info.tiling = std::max(number(member(shape, "tiling"), 1.0f), 0.0001f);
			} else {
				info.size = readPartSize(shape);
				info.renderable = member(shape, "renderable");
			}

			this->shapes_.emplace(uuid.as<std::string>(), info);
		}
	}
}

void gamegui::ShapeLibrary::load() {
	this->hasLoaded_ = true;

	for (const char* directory : SHAPE_SET_DIRECTORIES) {
		std::vector<platform::DirectoryEntry> entries;
		if (!this->fileSystem_.listDirectory(directory, entries, true, false))
			continue;

		for (const platform::DirectoryEntry& entry : entries) {
			if (entry.name.ends_with(".shapeset"))
				this->loadFile(std::string(directory) + "/" + entry.name);
		}
	}
}

std::optional<gamegui::ShapeInfo> gamegui::ShapeLibrary::find(const std::string& uuid) {
	if (!this->hasLoaded_)
		this->load();

	const auto found = this->shapes_.find(uuid);
	if (found == this->shapes_.end())
		return std::nullopt;

	return found->second;
}
