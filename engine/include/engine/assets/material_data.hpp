#ifndef VLX_ENGINE_ASSETS_MATERIAL_DATA_HPP
#define VLX_ENGINE_ASSETS_MATERIAL_DATA_HPP

#include <array>
#include <cstdint>
#include <string>

#include "vellumix/math/math.hpp"

namespace vlx::engine::assets
{
    enum class AlphaMode : uint8_t
    {
        Opaque,
        Mask
    };

    enum class SpecularPacking
    {
        OcclusionRoughnessMetal,
        Ordinary
    };

    struct MaterialData
    {
        static constexpr uint32_t k_noTexture = 0xFFFFFFFFu;

        std::string name;
        bool doubleSided{false};
        bool transparent{false};
        AlphaMode alphaMode{AlphaMode::Opaque};
        float alphaCutoff{0.5f};

        uint32_t baseColorTexture{k_noTexture};
        uint32_t normalTexture{k_noTexture};
        uint32_t metallicTexture{k_noTexture};
        uint32_t roughnessTexture{k_noTexture};
        uint32_t occlusionTexture{k_noTexture};
        uint32_t specularTexture{k_noTexture};
        uint32_t emissiveTexture{k_noTexture};
        uint32_t opacityTexture{k_noTexture};

        math::Vec4 baseColor{1.0f};
        math::Vec3 emissive{0.0f};

        float metallic{0.0f};
        float roughness{0.5f};
        // name, base colour factor, base colour texture index, alpha mode Opaque/Mask, alpha cutoff

        bool hasPackedSpecular() const;
        uint32_t findOrmTexture(SpecularPacking packing) const;
        std::array<uint32_t, 4> getUsedTextures(SpecularPacking packing) const;
    };
} //namespace vlx::engine::assets


#endif //VLX_ENGINE_ASSETS_MATERIAL_DATA_HPP
