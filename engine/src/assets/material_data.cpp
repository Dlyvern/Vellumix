#include "engine/assets/material_data.hpp"

namespace vlx::engine::assets
{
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

    std::array<uint32_t, 4> MaterialData::getUsedTextures(SpecularPacking packing) const
    {
        return {baseColorTexture, normalTexture, emissiveTexture, findOrmTexture(packing)};
    }
} //namespace vlx::engine::assets
