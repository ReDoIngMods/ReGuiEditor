#include "BlueprintScene.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>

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

// The axes of a shape are written as 1, 2, 3 for x, y, z and the same with a minus for the other way.
[[nodiscard]] static std::array<float, 3> axisDirection(int axis) {
	std::array<float, 3> direction = { 0.0f, 0.0f, 0.0f };
	if (axis != 0 && std::abs(axis) <= 3)
		direction[static_cast<size_t>(std::abs(axis) - 1)] = axis > 0 ? 1.0f : -1.0f;

	return direction;
}

[[nodiscard]] static std::array<float, 3> cross(const std::array<float, 3>& first, const std::array<float, 3>& second) {
	return { first[1] * second[2] - first[2] * second[1], first[2] * second[0] - first[0] * second[2], first[0] * second[1] - first[1] * second[0] };
}

std::vector<gamegui::SceneBox> gamegui::makeBlueprintScene(const base::JSONValue& blueprint, ShapeLibrary& shapes) {
	std::vector<SceneBox> boxes;

	const base::JSONValue& bodies = member(blueprint, "bodies");
	if (!bodies.isType(base::JSONType::Array))
		return boxes;

	for (const base::JSONValue& body : bodies.as<base::JSONArray>()) {
		const base::JSONValue& childs = member(body, "childs");
		if (!childs.isType(base::JSONType::Array))
			continue;

		for (const base::JSONValue& child : childs.as<base::JSONArray>()) {
			const base::JSONValue& shapeId = member(child, "shapeId");
			if (!shapeId.isType(base::JSONType::String))
				continue;

			const std::optional<ShapeInfo> shape = shapes.find(shapeId.as<std::string>());
			if (!shape)
				continue;

			SceneBox box;
			box.color = shape->color;

			// The colour of the child is its own; a hex like "7A7A7A".
			if (const base::JSONValue& color = member(child, "color"); color.isType(base::JSONType::String) && color.as<std::string>().size() >= 6) {
				const std::string& text = color.as<std::string>();
				const bool isHex = std::all_of(text.begin(), text.begin() + 6, [](unsigned char character) -> bool { return std::isxdigit(character) != 0; });
				if (isHex) {
					for (size_t channel = 0; channel < 3; ++channel)
						box.color[channel] = static_cast<float>(std::stoi(text.substr(channel * 2, 2), nullptr, 16)) / 255.0f;
				}
			}

			// A block has the size of its bounds; a part has the size that its file gives.
			const base::JSONValue& bounds = member(child, "bounds");
			if (bounds.isType(base::JSONType::Object))
				box.size = { number(member(bounds, "x"), 1.0f), number(member(bounds, "y"), 1.0f), number(member(bounds, "z"), 1.0f) };
			else
				box.size = shape->size;

			const std::array<float, 3> xAxis = axisDirection(static_cast<int>(number(member(child, "xaxis"), 1.0f)));
			const std::array<float, 3> zAxis = axisDirection(static_cast<int>(number(member(child, "zaxis"), 3.0f)));
			const std::array<float, 3> yAxis = cross(zAxis, xAxis);

			// A block is as large as its bounds along the world axes; a part is turned.
			if (!shape->isBlock) {
				box.axes = { xAxis, yAxis, zAxis };
				box.renderable = shape->renderable;
			} else {
				box.texture = shape->texture;
				box.normalMap = shape->normalMap;
				box.tiling = shape->tiling;
			}

			// The position is the corner of the shape that the axes start from.
			const base::JSONValue& position = member(child, "pos");
			const std::array<float, 3> corner = { number(member(position, "x"), 0.0f), number(member(position, "y"), 0.0f), number(member(position, "z"), 0.0f) };
			for (size_t component = 0; component < 3; ++component) {
				box.center[component] = corner[component]
					+ xAxis[component] * box.size[0] * 0.5f
					+ yAxis[component] * box.size[1] * 0.5f
					+ zAxis[component] * box.size[2] * 0.5f;
			}

			boxes.push_back(box);
		}
	}

	return boxes;
}

std::vector<gamegui::SceneBox> gamegui::makeShapeScene(const std::string& uuid, ShapeLibrary& shapes) {
	const std::optional<ShapeInfo> shape = shapes.find(uuid);
	if (!shape)
		return {};

	SceneBox box;
	box.size = shape->size;
	box.color = shape->color;
	box.renderable = shape->renderable;
	box.texture = shape->texture;
	box.normalMap = shape->normalMap;
	box.tiling = shape->tiling;
	return { box };
}
