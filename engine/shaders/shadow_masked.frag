#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inWorldPosition;
layout(location = 3) flat in uint inMaterialIndex;
layout(location = 4) flat in uint inObjectFlags;

#include "cutout_pass.glsl"

void main()
{
    if(isCutOut(pc.materials.items[inMaterialIndex], inUv))
        discard;
}
