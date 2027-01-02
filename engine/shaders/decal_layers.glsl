#ifndef VLX_DECAL_LAYERS_GLSL
#define VLX_DECAL_LAYERS_GLSL

#include "material_inputs.glsl"

const uint k_changesColor = 1u;
const uint k_changesNormal = 2u;
const uint k_changesRoughness = 4u;
const uint k_changesGlow = 8u;

struct DecalLayers
{
    vec4 color;
    vec4 slope;
    vec4 roughness;
    vec4 glow;
};

vec4 makeShare(MaterialData material, uint change, float share)
{
    return vec4((material.decalChanges & change) != 0u ? share : 0.0);
}

DecalLayers makeDecalLayers(MaterialData material, MaterialInputs inputs, vec3 right, vec3 up, float share)
{
    const float k_flattestNormal = 0.05;
    const float k_textureError = 0.03;

    vec3 normal = inputs.hasNormal ? inputs.normal : vec3(0.0, 0.0, 1.0);
    vec3 slope = (right * normal.x - up * normal.y) / max(normal.z, k_flattestNormal);
    float glowShare = share * clamp(inputs.alpha * inputs.opacity / k_textureError - 1.0, 0.0, 1.0);

    DecalLayers layers;
    layers.color = vec4(inputs.baseColor, 1.0) * makeShare(material, k_changesColor, share);
    layers.slope = vec4(slope, 1.0) * makeShare(material, k_changesNormal, inputs.hasNormal ? share : 0.0);
    layers.roughness = vec4(clamp(vec3(inputs.roughness, inputs.metallic, inputs.occlusion), 0.0, 1.0), 1.0) * makeShare(material, k_changesRoughness, share);
    layers.glow = vec4(inputs.emissive * makeShare(material, k_changesGlow, glowShare).rgb, min(layers.color.a / (1.0 - k_textureError), 1.0));

    return layers;
}

#endif
