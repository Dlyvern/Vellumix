#ifndef VLX_DECAL_DATA_GLSL
#define VLX_DECAL_DATA_GLSL

#include "material_data.glsl"

struct Decal
{
    mat4 boxToClip;
    mat4 worldToBox;
    vec3 right;
    uint materialIndex;
    vec3 up;
    float strength;
    vec3 facing;
    float softEnds;
    vec2 angleFade;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Decals
{
    Decal items[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer DecalView
{
    mat4 clipToWorld;
    Materials materials;
    Decals decals;
    uvec2 boxValues;
    vec2 size;
    uint depthTexture;
    float textureBias;
    float materialTime;
    float exposure;
};

layout(push_constant) uniform PushConstants
{
    DecalView view;
} pc;

#endif
