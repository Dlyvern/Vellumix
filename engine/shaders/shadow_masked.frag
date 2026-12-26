#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "cutout.glsl"

layout(location = 0) in vec2 inUv;
layout(location = 3) flat in uint inMaterialIndex;

layout(push_constant) uniform PushConstants
{
    layout(offset = 72) Materials materials;
} pc;

void main()
{
    if(isCutOut(pc.materials.items[inMaterialIndex], inUv))
        discard;
}
