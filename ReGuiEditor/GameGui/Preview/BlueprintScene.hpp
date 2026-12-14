#pragma once
#include "PreviewScene.hpp"
#include "ShapeLibrary.hpp"

#include <Base/Json/JSONValue.hpp>

#include <string>
#include <vector>

namespace gamegui {
	// The boxes of a blueprint: one for each of its blocks and parts that the shape library knows. Empty if the blueprint has none.
	[[nodiscard]] std::vector<SceneBox> makeBlueprintScene(const base::JSONValue& blueprint, ShapeLibrary& shapes);

	// A single shape, as it is in the shape sets. Empty if the library does not know it.
	[[nodiscard]] std::vector<SceneBox> makeShapeScene(const std::string& uuid, ShapeLibrary& shapes);
}
