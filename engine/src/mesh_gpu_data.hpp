#ifndef VLX_ENGINE_MESH_GPU_DATA_HPP
#define VLX_ENGINE_MESH_GPU_DATA_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/model_data.hpp"

#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vlx::engine
{
    constexpr uint32_t k_noTexture = 0xFFFFFFFFu;

    struct ObjectGpuData
    {
        math::Mat4 model{1.0f};
        math::Vec3 normalX{1.0f, 0.0f, 0.0f};
        float sway{0.0f};
        math::Vec3 normalY{0.0f, 1.0f, 0.0f};
        float foot{0.0f};
        math::Vec3 normalZ{0.0f, 0.0f, 1.0f};
        float height{0.0f};
        assets::VertexGrid grid;
    };

    static_assert(sizeof(ObjectGpuData) == 128, "ObjectGpuData must match ObjectData in mesh_data.glsl and Object in cull_data.glsl");

    struct InstanceGpuData
    {
        uint32_t objectIndex{0};
        uint32_t materialIndex{0};
    };

    static_assert(sizeof(InstanceGpuData) == 8, "InstanceGpuData must match the shader Instance struct");

    struct MaterialGpuData
    {
        math::Vec4 baseColorFactor{1.0f};
        uint32_t baseColorTexture{k_noTexture};
        uint32_t normalTexture{k_noTexture};
        uint32_t ormTexture{k_noTexture};
        float alphaCutoff{0.5f};
        float metallic{0.0f};
        float roughness{0.5f};
        float occlusionStrength{1.0f};
        uint32_t doubleSided{0};
        math::Vec3 emissive{0.0f};
        uint32_t emissiveTexture{k_noTexture};
        math::Vec3 subsurfaceColor{1.0f};
        float subsurface{0.0f};
        float flutter{0.0f};
        float opacity{1.0f};
        math::Vec2 repeat{1.0f};
        math::Vec3 tint{1.0f};
        float refraction{1.5f};
        float thickness{0.0f};
        float glowBrightness{0.0f};
        uint32_t firstBoxValue{0};
        uint32_t padding{0};

        static MaterialGpuData make(const Material& material, const AssetStore& assets, float emissiveStrength);
    };

    static_assert(sizeof(MaterialGpuData) == 128 && offsetof(MaterialGpuData, flutter) == 80 && offsetof(MaterialGpuData, repeat) == 88 && offsetof(MaterialGpuData, tint) == 96 && offsetof(MaterialGpuData, thickness) == 112 && offsetof(MaterialGpuData, glowBrightness) == 116 && offsetof(MaterialGpuData, firstBoxValue) == 120, "MaterialGpuData must match the shader MaterialData struct");

    struct BoxValueGpuData
    {
        uint32_t texture{k_noTexture};
        math::Vec3 value{0.0f};

        bool operator==(const BoxValueGpuData&) const = default;

        static std::vector<BoxValueGpuData> make(const Material& material, const AssetStore& assets);
    };

    static_assert(sizeof(BoxValueGpuData) == 16, "BoxValueGpuData must match BoxValues in material_boxes.glsl");
} //namespace vlx::engine

#endif //VLX_ENGINE_MESH_GPU_DATA_HPP
