#ifndef VLX_ENGINE_ASSETS_MATERIAL_DATA_HPP
#define VLX_ENGINE_ASSETS_MATERIAL_DATA_HPP

#include <cstdint>
#include <string>

#include "vellumix/math/math.hpp"

namespace vlx::engine::assets
{
    enum class AlphaMode : uint8_t
    {
        Opaque,
        Mask,
        Translucent,
        Decal
    };

    struct DecalChanges
    {
        bool color{true};
        bool normal{true};
        bool roughness{true};
        bool glow{false};

        bool operator==(const DecalChanges&) const = default;
    };

    enum class SpecularPacking
    {
        OcclusionRoughnessMetal,
        Ordinary
    };

    struct MaterialData
    {
        static constexpr uint32_t k_noTexture = 0xFFFFFFFFu;
        static constexpr float k_usualOpacity = 0.1f;
        static constexpr float k_usualRefraction = 1.5f;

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

        static constexpr float getUsualOpacity(AlphaMode surface) { return surface == AlphaMode::Decal ? 1.0f : k_usualOpacity; }
        static constexpr float getUsualRoughness(AlphaMode surface) { return surface == AlphaMode::Translucent ? 0.0f : 0.5f; }

        AlphaMode getSurface() const;
        float getOpacity() const;
        bool hasPackedSpecular() const;
        uint32_t findOrmTexture(SpecularPacking packing) const;
    };
} //namespace vlx::engine::assets


#endif //VLX_ENGINE_ASSETS_MATERIAL_DATA_HPP
