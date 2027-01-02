#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "material_data.glsl"

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inWorldPosition;
layout(location = 3) flat in uint inMaterialIndex;
layout(location = 4) flat in uint inObjectFlags;

layout(location = 0) out float outValue;

layout(push_constant) uniform PushConstants
{
    layout(offset = 72) Materials materials;
    layout(offset = 80) float value;
    layout(offset = 104) uvec2 boxValues;
    layout(offset = 112) vec3 viewer;
    float materialTime;
} pc;

uvec2 findBoxValues()
{
    return pc.boxValues;
}

float findMaterialTime()
{
    return pc.materialTime;
}

float findFacing()
{
    return abs(dot(normalize(inNormal), normalize(pc.viewer - inWorldPosition)));
}

#include "cutout_hooks.glsl"

void main()
{
    if(isCutOut(pc.materials.items[inMaterialIndex], inUv))
        discard;

    outValue = pc.value;
}
