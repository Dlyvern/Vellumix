#include "mesh_gpu_data.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::engine
{
    void ObjectGpuData::setSway(float sway)
    {
        const long steps = std::lround(std::clamp(sway, 0.0f, 1.0f) * static_cast<float>(k_swayMask));
        swayAndFlags = (swayAndFlags & ~k_swayMask) | static_cast<uint32_t>(steps);
    }

    void ObjectGpuData::setReceivesDecals(bool receivesDecals)
    {
        swayAndFlags = receivesDecals ? swayAndFlags & ~k_receivesNoDecals : swayAndFlags | k_receivesNoDecals;
    }

    float ObjectGpuData::getSway() const
    {
        return static_cast<float>(swayAndFlags & k_swayMask) / static_cast<float>(k_swayMask);
    }

    bool ObjectGpuData::receivesDecals() const
    {
        return (swayAndFlags & k_receivesNoDecals) == 0;
    }

    GroundGpuData GroundGpuData::make(uint32_t steepMaterial, float steepAngle, float uvPerMetre)
    {
        return {steepMaterial, std::cos(math::radians(steepAngle + k_softAngle)), std::cos(math::radians(steepAngle - k_softAngle)), uvPerMetre};
    }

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
        data.decalChanges = uint32_t(material.decalChanges.color) | uint32_t(material.decalChanges.normal) << 1 | uint32_t(material.decalChanges.roughness) << 2 | uint32_t(material.decalChanges.glow) << 3;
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
