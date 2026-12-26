#ifndef VLX_ENGINE_ASSETS_MODEL_DATA_HPP
#define VLX_ENGINE_ASSETS_MODEL_DATA_HPP

#include "vellumix/math/math.hpp"

#include "material_data.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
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

    struct MeshLevel
    {
        uint32_t indexOffset{0};
        uint32_t indexCount{0};
        float error{0.0f};
    };

    struct MeshPart
    {
        static constexpr uint32_t k_noMaterial = 0xFFFFFFFFu;

        uint32_t indexOffset{0};
        uint32_t indexCount{0};
        uint32_t materialIndex{k_noMaterial};
        std::vector<MeshLevel> levels;
    };

    struct MeshData
    {
        std::string name;
        std::vector<MeshVertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<MeshPart> parts;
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
    };

    struct ModelData
    {
        std::vector<MeshData> meshes;
        std::vector<MeshInstance> instances;
        std::vector<TextureRef> texturesData;
        std::vector<MaterialData> materialsData;
        double loadMs{0.0};

        uint64_t getVertexCount() const;
        uint64_t getTriangleCount() const;
    };

    bool loadModel(const std::filesystem::path& path, ModelData& out);

    std::span<const std::string_view> getSupportedModelExtensions();
    bool isSupportedModel(const std::filesystem::path& path);

} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MODEL_DATA_HPP
