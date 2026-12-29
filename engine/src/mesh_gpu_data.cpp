#include "mesh_gpu_data.hpp"

namespace vlx::engine
{
    MaterialGpuData MaterialGpuData::make(const Material& material, const AssetStore& assets, float emissiveStrength)
    {
        const auto findTexture = [&assets](TextureId id)
        {
            const gpu::Texture* texture = assets.get(id);
            return texture ? texture->getIndex() : k_noTexture;
        };

        MaterialGpuData data;
        data.baseColorFactor = material.baseColorFactor;
        data.baseColorTexture = findTexture(material.baseColor);
        data.normalTexture = findTexture(material.normal);
        data.ormTexture = findTexture(material.orm);
        data.alphaCutoff = material.alphaCutoff;
        data.metallic = material.metallic;
        data.roughness = material.roughness;
        data.occlusionStrength = material.occlusionStrength;
        data.doubleSided = material.doubleSided ? 1 : 0;
        data.emissive = material.emissiveColor * (material.emissiveLuminance * emissiveStrength);
        data.emissiveTexture = findTexture(material.emissive);
        data.subsurfaceColor = material.subsurfaceColor;
        data.subsurface = material.subsurface;
        data.flutter = material.flutter;
        return data;
    }
} //namespace vlx::engine
