#pragma once
#include <Base/Json/JSONValue.hpp>

#include <Render/ResourceManager.hpp>

#include <array>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace platform {
	class FileSystem;
}

namespace gamegui {
	struct MeshVertex {
		std::array<float, 3> position = { 0.0f, 0.0f, 0.0f };
		std::array<float, 3> normal = { 0.0f, 0.0f, 1.0f };
		std::array<float, 2> uv = { 0.0f, 0.0f };
	};

	// The part of a mesh that has one picture on it.
	struct GpuSubMesh {
		rend::VertexBufferHandle vertices;
		rend::IndexBufferHandle indices;
		uint32_t indexCount = 0;

		// Null if the part has none, and it is drawn in its colour.
		rend::Texture2DHandle diffuse;
	};

	struct GpuMesh {
		std::vector<GpuSubMesh> subMeshes;

		// The box around all the vertices.
		std::array<float, 3> boundsMin = { 0.0f, 0.0f, 0.0f };
		std::array<float, 3> boundsMax = { 0.0f, 0.0f, 0.0f };
	};

	// The models of the parts of the game, read from the renderables that the shape sets name and the meshes they name, on the GPU.
	// Only the most detailed level of a renderable is read, and only its geometry and its diffuse picture: no bones, no animation, no other pictures.
	class MeshLibrary final {
		rend::ResourceManager& resources_;
		platform::FileSystem& fileSystem_;

		std::unordered_map<std::string, std::shared_ptr<const GpuMesh>> meshes_; // By the path of the renderable, or its content
		std::unordered_map<std::string, rend::Texture2DHandle> textures_;

		[[nodiscard]] std::shared_ptr<const GpuMesh> load(const base::JSONValue& renderable);
	public:
		MeshLibrary(rend::ResourceManager& resources, platform::FileSystem& fileSystem) : resources_(resources), fileSystem_(fileSystem) {}

		// The model of a renderable, which is a path or its content. Null if it cannot be read.
		[[nodiscard]] std::shared_ptr<const GpuMesh> find(const base::JSONValue& renderable);

		// The picture at the path, null if it cannot be read.
		[[nodiscard]] rend::Texture2DHandle loadTexture(const std::string& path);
	};
}
