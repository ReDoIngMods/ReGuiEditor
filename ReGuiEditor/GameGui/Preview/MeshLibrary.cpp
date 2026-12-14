#include "MeshLibrary.hpp"

#include <Base/Json/JSONHash.hpp>
#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>
#include <Platform/FileSystem/FileSystem.hpp>

#include <FreeImage/FreeImage.h>

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

constexpr unsigned int IMPORT_FLAGS = aiProcess_Triangulate | aiProcess_JoinIdenticalVertices | aiProcess_GenSmoothNormals | aiProcess_FlipUVs;

[[nodiscard]] static const base::JSONValue& member(const base::JSONValue& object, const char* key) {
	static const base::JSONValue none;
	if (!object.isType(base::JSONType::Object))
		return none;

	const std::unordered_map<std::string, base::JSONValue>& values = object.as<base::JSONObject>().getValues();
	const auto found = values.find(key);
	return found == values.end() ? none : found->second;
}

[[nodiscard]] static std::string text(const base::JSONValue& value) {
	return value.isType(base::JSONType::String) ? value.as<std::string>() : std::string();
}

// The picture of a sub mesh: `textures.diffuse`, or the first of `textureList`.
[[nodiscard]] static std::string diffusePath(const base::JSONValue& subMesh) {
	if (const std::string diffuse = text(member(member(subMesh, "textures"), "diffuse")); !diffuse.empty())
		return diffuse;

	const base::JSONValue& list = member(subMesh, "textureList");
	if (list.isType(base::JSONType::Array) && !list.as<base::JSONArray>().empty())
		return text(list.as<base::JSONArray>()[0]);

	return {};
}

rend::Texture2DHandle gamegui::MeshLibrary::loadTexture(const std::string& path) {
	if (const auto cached = this->textures_.find(path); cached != this->textures_.end())
		return cached->second;

	rend::Texture2DHandle texture;
	std::vector<uint8_t> fileData;
	if (this->fileSystem_.readFile(path, fileData)) {
		FIMEMORY* memory = FreeImage_OpenMemory(fileData.data(), static_cast<DWORD>(fileData.size()));
		const FREE_IMAGE_FORMAT format = FreeImage_GetFileTypeFromMemory(memory, 0);
		FIBITMAP* bitmap = format != FIF_UNKNOWN ? FreeImage_LoadFromMemory(format, memory) : nullptr;
		FreeImage_CloseMemory(memory);

		if (bitmap && (FreeImage_GetImageType(bitmap) != FIT_BITMAP || FreeImage_GetBPP(bitmap) != 32)) {
			FIBITMAP* converted = FreeImage_ConvertTo32Bits(bitmap);
			FreeImage_Unload(bitmap);
			bitmap = converted;
		}

		// The pictures are read from the top, like the coordinates of the meshes after they are flipped.
		if (bitmap && FreeImage_FlipVertical(bitmap)) {
			const uint32_t width = FreeImage_GetWidth(bitmap);
			const uint32_t height = FreeImage_GetHeight(bitmap);
			uint8_t* bits = FreeImage_GetBits(bitmap);

			const size_t byteCount = static_cast<size_t>(width) * height * 4;
			for (size_t index = 0; index < byteCount; index += 4)
				std::swap(bits[index], bits[index + 2]);

			texture = this->resources_.createTexture2D(width, height, rend::Format::RGBA8_UNORM, rend::Texture2DFlags::ShaderResource);
			if (texture && !texture->writeDataRegion(bits, byteCount, 0, 0, width, height, width * 4))
				texture.reset();
		}

		if (bitmap)
			FreeImage_Unload(bitmap);
	}

	if (!texture)
		LOG_WARNING(CATEGORY_GUI, "The picture '{}' of a preview could not be read.", path);

	this->textures_.emplace(path, texture);
	return texture;
}

std::shared_ptr<const gamegui::GpuMesh> gamegui::MeshLibrary::load(const base::JSONValue& renderable) {
	// The renderable is a file, or the content of one.
	base::JSONValue document;
	if (renderable.isType(base::JSONType::String)) {
		if (!this->fileSystem_.readJsonFile(renderable.as<std::string>(), document))
			return nullptr;
	} else {
		document = renderable;
	}

	// Only the most detailed level.
	const base::JSONValue& levels = member(document, "lodList");
	if (!levels.isType(base::JSONType::Array) || levels.as<base::JSONArray>().empty())
		return nullptr;

	const base::JSONValue& level = levels.as<base::JSONArray>()[0];
	const std::string meshPath = text(member(level, "mesh"));
	if (meshPath.empty())
		return nullptr;

	std::vector<uint8_t> meshData;
	if (!this->fileSystem_.readFile(meshPath, meshData))
		return nullptr;

	const std::string extension = meshPath.substr(meshPath.find_last_of('.') + 1);

	Assimp::Importer importer;
	const aiScene* scene = importer.ReadFileFromMemory(meshData.data(), meshData.size(), 0, extension.c_str());
	if (!scene || !scene->mRootNode) {
		LOG_WARNING(CATEGORY_GUI, "The mesh '{}' could not be read: {}", meshPath, importer.GetErrorString());
		return nullptr;
	}

	// The importer turns the scene to its own axes when the file says another way is up. The game reads the coordinates as they are.
	scene->mRootNode->mTransformation = aiMatrix4x4();
	scene = importer.ApplyPostProcessing(IMPORT_FLAGS);
	if (!scene)
		return nullptr;

	const base::JSONValue& subMeshMap = member(level, "subMeshMap");
	const base::JSONValue& subMeshList = member(level, "subMeshList");

	auto mesh = std::make_shared<GpuMesh>();
	constexpr float HIGHEST = std::numeric_limits<float>::max();
	mesh->boundsMin = { HIGHEST, HIGHEST, HIGHEST };
	mesh->boundsMax = { -HIGHEST, -HIGHEST, -HIGHEST };

	for (unsigned int meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
		const aiMesh* source = scene->mMeshes[meshIndex];

		// The sub mesh of the renderable is found by the name of the material, or by the place of the mesh.
		base::JSONValue subMesh;
		if (source->mMaterialIndex < scene->mNumMaterials) {
			aiString name;
			if (scene->mMaterials[source->mMaterialIndex]->Get(AI_MATKEY_NAME, name) == AI_SUCCESS)
				subMesh = member(subMeshMap, name.C_Str());
		}

		if (subMesh.isType(base::JSONType::None) && subMeshList.isType(base::JSONType::Array) && meshIndex < subMeshList.as<base::JSONArray>().size())
			subMesh = subMeshList.as<base::JSONArray>()[meshIndex];

		// A sub mesh that the renderable hides is not drawn.
		if (const base::JSONValue& hidden = member(subMesh, "hidden"); hidden.isType(base::JSONType::Boolean) && hidden.as<bool>())
			continue;

		std::vector<MeshVertex> vertices(source->mNumVertices);
		for (unsigned int index = 0; index < source->mNumVertices; ++index) {
			MeshVertex& vertex = vertices[index];
			vertex.position = { source->mVertices[index].x, source->mVertices[index].y, source->mVertices[index].z };

			if (source->HasNormals())
				vertex.normal = { source->mNormals[index].x, source->mNormals[index].y, source->mNormals[index].z };

			if (source->HasTextureCoords(0))
				vertex.uv = { source->mTextureCoords[0][index].x, source->mTextureCoords[0][index].y };

			for (size_t axis = 0; axis < 3; ++axis) {
				mesh->boundsMin[axis] = std::min(mesh->boundsMin[axis], vertex.position[axis]);
				mesh->boundsMax[axis] = std::max(mesh->boundsMax[axis], vertex.position[axis]);
			}
		}

		std::vector<uint32_t> indices;
		for (unsigned int faceIndex = 0; faceIndex < source->mNumFaces; ++faceIndex) {
			const aiFace& face = source->mFaces[faceIndex];
			if (face.mNumIndices == 3)
				indices.insert(indices.end(), face.mIndices, face.mIndices + 3);
		}

		if (vertices.empty() || indices.empty())
			continue;

		GpuSubMesh part;
		part.vertices = this->resources_.createVertexBuffer(static_cast<uint32_t>(sizeof(MeshVertex)), static_cast<uint32_t>(vertices.size()), vertices.data());
		part.indices = this->resources_.createIndexBuffer(rend::IndexBufferFormat::UInt32, static_cast<uint32_t>(indices.size()), indices.data());
		part.indexCount = static_cast<uint32_t>(indices.size());

		if (const std::string diffuse = diffusePath(subMesh); !diffuse.empty() && source->HasTextureCoords(0))
			part.diffuse = this->loadTexture(diffuse);

		if (part.vertices && part.indices)
			mesh->subMeshes.push_back(std::move(part));
	}

	if (mesh->subMeshes.empty())
		return nullptr;

	LOG_INFO(CATEGORY_GUI, "Preview mesh '{}': {} parts, bounds ({}, {}, {}) to ({}, {}, {}).", meshPath, mesh->subMeshes.size(),
		mesh->boundsMin[0], mesh->boundsMin[1], mesh->boundsMin[2], mesh->boundsMax[0], mesh->boundsMax[1], mesh->boundsMax[2]);

	return mesh;
}

std::shared_ptr<const gamegui::GpuMesh> gamegui::MeshLibrary::find(const base::JSONValue& renderable) {
	if (renderable.isType(base::JSONType::None) || renderable.isType(base::JSONType::Null))
		return nullptr;

	const std::string key = renderable.isType(base::JSONType::String) ? renderable.as<std::string>() : std::to_string(std::hash<base::JSONValue>()(renderable));

	if (const auto cached = this->meshes_.find(key); cached != this->meshes_.end())
		return cached->second;

	std::shared_ptr<const GpuMesh> mesh = this->load(renderable);
	this->meshes_.emplace(key, mesh);
	return mesh;
}
