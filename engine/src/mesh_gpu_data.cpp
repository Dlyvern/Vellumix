#include "mesh_gpu_data.hpp"

namespace vlx::engine
{
    MaterialGpuData MaterialGpuData::make(const Material& material, const AssetStore& assets, float emissiveStrength)
    {
        MaterialGpuData data;
        data.baseColorFactor = material.baseColorFactor;
        data.baseColorTexture = assets.getShaderIndex(material.baseColor);
        data.normalTexture = assets.getShaderIndex(material.normal);
        data.ormTexture = assets.getShaderIndex(material.orm);
        data.alphaCutoff = material.alphaCutoff;
        data.metallic = material.metallic;
        data.roughness = material.roughness;
        data.occlusionStrength = material.occlusionStrength;
        data.doubleSided = material.doubleSided ? 1 : 0;
        data.glowBrightness = material.emissiveLuminance * emissiveStrength;
        data.emissive = material.emissiveColor * data.glowBrightness;
        data.emissiveTexture = assets.getShaderIndex(material.emissive);
        data.subsurfaceColor = material.subsurfaceColor;
        data.subsurface = material.subsurface;
        data.flutter = material.flutter;
        data.opacity = material.opacity;
        data.repeat = material.repeat;
        data.tint = material.tint;
        data.refraction = material.refraction;
        data.thickness = material.thickness;
        return data;
    }

    std::vector<BoxValueGpuData> BoxValueGpuData::make(const Material& material, const AssetStore& assets)
    {
        std::vector<BoxValueGpuData> values;
        values.reserve(material.shaderValues.size());

        for(const ShaderValue& value : material.shaderValues)
            values.push_back({value.texture ? assets.getShaderIndex(*value.texture) : k_noTexture, value.value});

        return values;
    }
} //namespace vlx::engine
