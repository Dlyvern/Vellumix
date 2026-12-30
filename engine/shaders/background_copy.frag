#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out float outCloseness;

layout(push_constant) uniform PushConstants
{
    uint colorTexture;
    uint depthTexture;
    uint scatterTexture;
    float closenessScale;
    float closenessOffset;
} pc;

const float k_maxColor = 65000.0;

vec4 load(uint index)
{
    return texelFetch(sampler2D(textures[index], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0);
}

void main()
{
    outColor = vec4(0.0);
    outCloseness = 0.0;

    if(load(pc.scatterTexture).r <= 0.0)
        return;

    outColor = vec4(clamp(load(pc.colorTexture).rgb, vec3(0.0), vec3(k_maxColor)), 1.0);
    outCloseness = max(load(pc.depthTexture).r * pc.closenessScale + pc.closenessOffset, 0.0);
}
