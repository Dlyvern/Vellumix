#ifndef VLX_ENGINE_ASSETS_MODEL_DATA_HPP
#define VLX_ENGINE_ASSETS_MODEL_DATA_HPP

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include "material_data.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::engine::assets
{
    struct MeshVertex
    {
        math::Vec3 position;
        math::Vec3 normal;
        math::Vec2 uv;
    };

    struct TriangleGroup
    {
        uint32_t indexOffset{0};
        uint32_t indexCount{0};
        math::Vec3 center{0.0f};
        float radius{0.0f};
        std::array<int8_t, 3> facing{};
        int8_t facingLimit{0};
    };

    struct GroupRange
    {
        uint32_t first{0};
        uint32_t count{0};

        bool operator==(const GroupRange&) const = default;
    };

    struct MeshLevel
    {
        uint32_t indexOffset{0};
        uint32_t indexCount{0};
        float error{0.0f};
        GroupRange groups;
    };

    struct MeshPart
    {
        static constexpr uint32_t k_noMaterial = 0xFFFFFFFFu;

        uint32_t indexOffset{0};
        uint32_t indexCount{0};
        uint32_t materialIndex{k_noMaterial};
        float textureDensity{0.0f};
        GroupRange groups;
        std::vector<MeshLevel> levels;
        uint32_t vertexOffset{0};
        std::optional<math::AABB> bounds;
    };

    struct MeshData
    {
        std::string name;
        std::vector<MeshVertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<TriangleGroup> groups;
        std::vector<MeshPart> parts;
    };

    struct VertexGrid
    {
        math::Vec3 origin{0.0f};
        float step{1.0f};

        math::Mat4 toMatrix() const;
    };

    struct PackedVertex
    {
        std::array<uint32_t, 3> positionAndNormal{};
        math::Vec2 uv{0.0f};
    };

    struct PackedMesh
    {
        std::string name;
        VertexGrid grid;
        math::AABB bounds;
        std::vector<PackedVertex> vertices;
        std::vector<uint32_t> indexWords;
        bool hasShortIndices{false};
        std::vector<TriangleGroup> groups;
        std::vector<MeshPart> parts;

        uint32_t getIndicesPerWord() const { return hasShortIndices ? 2 : 1; }
    };

    struct MeshInstance
    {
        std::string name;
        uint32_t meshIndex{0};
        math::Vec3 position{0.0f};
        math::Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        math::Vec3 scale{1.0f};
    };

    struct TextureRef
    {
        std::filesystem::path path;
        std::vector<std::byte> embedded;
        bool srgb{false};
        std::string originalPath;
    };

    struct ModelData
    {
        std::vector<MeshData> meshes;
        std::vector<PackedMesh> packedMeshes;
        std::vector<MeshInstance> instances;
        std::vector<TextureRef> texturesData;
        std::vector<MaterialData> materialsData;
        double loadMs{0.0};

        uint64_t getVertexCount() const;
        uint64_t getTriangleCount() const;
    };

    bool loadModel(const std::filesystem::path& path, ModelData& out, const std::function<bool(float)>& onProgress = {});

    std::span<const std::string_view> getSupportedModelExtensions();
    bool isSupportedModel(const std::filesystem::path& path);

} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MODEL_DATA_HPP
