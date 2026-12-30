#include "engine/assets/material_data.hpp"

namespace vlx::engine::assets
{
    AlphaMode MaterialData::getSurface() const
    {
        return transparent ? AlphaMode::Translucent : alphaMode;
    }

    float MaterialData::getOpacity() const
    {
        return baseColor.a < 1.0f ? baseColor.a : k_usualOpacity;
    }

    bool MaterialData::hasPackedSpecular() const
    {
        return specularTexture != k_noTexture && metallicTexture == k_noTexture && roughnessTexture == k_noTexture;
    }

    uint32_t MaterialData::findOrmTexture(SpecularPacking packing) const
    {
        if(roughnessTexture != k_noTexture && roughnessTexture == metallicTexture)
            return roughnessTexture;

        return packing == SpecularPacking::OcclusionRoughnessMetal && hasPackedSpecular() ? specularTexture : k_noTexture;
    }
} //namespace vlx::engine::assets
