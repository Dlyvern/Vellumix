#ifndef VLX_MATERIAL_DATA_GLSL
#define VLX_MATERIAL_DATA_GLSL

struct MaterialData
{
    vec4 baseColorFactor;
    uint baseColorTexture;
    uint normalTexture;
    uint ormTexture;
    float alphaCutoff;
    float metallic;
    float roughness;
    float occlusionStrength;
    uint doubleSided;
    vec3 emissive;
    uint emissiveTexture;
    vec3 subsurfaceColor;
    float subsurface;
    float flutter;
    float opacity;
    vec2 repeat;
    vec3 tint;
    float refraction;
    float thickness;
    float glowBrightness;
    uint firstBoxValue;
    uint decalChanges;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Materials
{
    MaterialData items[];
};

#endif
