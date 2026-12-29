#ifndef VLX_ENGINE_MESH_GPU_DATA_HPP
#define VLX_ENGINE_MESH_GPU_DATA_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/model_data.hpp"

#include "vellumix/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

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
        std::array<float, 3> padding{};

        static MaterialGpuData make(const Material& material, const AssetStore& assets, float emissiveStrength);
    };

    static_assert(sizeof(MaterialGpuData) == 96 && offsetof(MaterialGpuData, flutter) == 80, "MaterialGpuData must match the shader MaterialData struct");
} //namespace vlx::engine

#endif //VLX_ENGINE_MESH_GPU_DATA_HPP
