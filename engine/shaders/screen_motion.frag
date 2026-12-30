#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec2 outMotion;
layout(location = 1) out float outDepth;
layout(location = 2) out float outDoubt;

layout(push_constant) uniform PushConstants
{
    uint motionTexture;
    uint depthTexture;
} pc;

vec2 load(uint index)
{
    return texelFetch(sampler2D(textures[index], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).rg;
}

void main()
{
    outMotion = load(pc.motionTexture);
    outDepth = load(pc.depthTexture).r;
    outDoubt = 0.0;
}
