#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

layout(constant_id = 0) const bool k_alphaMask = false;

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec3 inNow;
layout(location = 2) in vec3 inBefore;
layout(location = 3) flat in uint inMaterialIndex;
layout(location = 4) in vec3 inNormal;
layout(location = 5) in vec3 inWorldPosition;

layout(location = 0) out vec2 outMotion;

#include "cutout_pass.glsl"

void main()
{
    if(k_alphaMask && isCutOut(pc.materials.items[inMaterialIndex], inUv))
        discard;

    vec2 now = inNow.xy / inNow.z;
    vec2 before = inBefore.xy / inBefore.z;

    outMotion = (now - before) * 0.5;
}
