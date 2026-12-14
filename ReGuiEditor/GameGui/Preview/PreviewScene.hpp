#pragma once
#include <Base/Json/JSONValue.hpp>

#include <array>

namespace gamegui {
	// A shape of a scene: where its middle is, which way its three sides point (unit vectors), how long they are, and what colour it is.
	// A box is drawn as a box. A part has the renderable that the game draws it with, which is its model.
	struct SceneBox {
		std::array<float, 3> center = { 0.0f, 0.0f, 0.0f };
		std::array<std::array<float, 3>, 3> axes = { { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } } };
		std::array<float, 3> size = { 1.0f, 1.0f, 1.0f };
		std::array<float, 3> color = { 0.6f, 0.6f, 0.6f };

		// The path of a renderable file or its content, as the shape set has it. Empty for a box.
		base::JSONValue renderable;

		// The picture of a block, which repeats every `tiling` cells, along the grid of the blueprint. Empty if there is none.
		std::string texture;
		std::string normalMap;
		float tiling = 1.0f;
	};
}
