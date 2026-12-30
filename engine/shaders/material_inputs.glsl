#ifndef VLX_MATERIAL_INPUTS_GLSL
#define VLX_MATERIAL_INPUTS_GLSL

#include "bindless.glsl"
#include "material_data.glsl"

struct MaterialInputs
{
    vec3 baseColor;
    vec3 normal;
    bool hasNormal;
    float roughness;
    float metallic;
    float occlusion;
    vec3 emissive;
    vec3 subsurface;
    float opacity;
};

vec3 sampleNormalTexture(uint index, vec2 uv)
{
    vec2 xy = sampleMaterialTexture(index, uv).rg * 2.0 - 1.0;
    return vec3(xy, sqrt(max(1.0 - dot(xy, xy), 0.0)));
}

#ifdef VLX_CUSTOM_MATERIAL

#include "material_boxes.glsl"
#include "custom_material.glsl"

#else

MaterialInputs loadMaterialInputs(MaterialData material, vec2 uv)
{
    MaterialInputs inputs;
    inputs.baseColor = material.baseColorFactor.rgb;
    inputs.normal = vec3(0.0, 0.0, 1.0);
    inputs.hasNormal = material.normalTexture != k_noTexture;
    inputs.roughness = material.roughness;
    inputs.metallic = material.metallic;
    inputs.occlusion = 1.0;
    inputs.emissive = material.emissive;
    inputs.subsurface = material.subsurfaceColor * material.subsurface;
    inputs.opacity = material.opacity;

    if(material.baseColorTexture != k_noTexture)
        inputs.baseColor *= sampleMaterialTexture(material.baseColorTexture, uv).rgb;

    if(inputs.hasNormal)
        inputs.normal = sampleNormalTexture(material.normalTexture, uv);

    if(material.ormTexture != k_noTexture)
    {
        vec3 orm = sampleMaterialTexture(material.ormTexture, uv).rgb;
        inputs.occlusion = mix(1.0, orm.r, material.occlusionStrength);
        inputs.roughness *= orm.g;
        inputs.metallic *= orm.b;
    }

    if(material.emissiveTexture != k_noTexture)
        inputs.emissive *= sampleMaterialTexture(material.emissiveTexture, uv).rgb;

    return inputs;
}

#endif

#endif
