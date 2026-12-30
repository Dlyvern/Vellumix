#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out float outCloseness;

layout(push_constant) uniform PushConstants
{
    uint colorTexture;
    uint closenessTexture;
    vec2 sourceTexel;
    vec2 targetTexel;
} pc;

void add(vec2 offset, float weight)
{
    vec2 uv = gl_FragCoord.xy * pc.targetTexel + offset * pc.sourceTexel;

    outColor += textureLod(sampler2D(textures[pc.colorTexture], samplers[k_samplerLinearClamp]), uv, 0.0) * weight;
    outCloseness += textureLod(sampler2D(textures[pc.closenessTexture], samplers[k_samplerLinearClamp]), uv, 0.0).r * weight;
}

void main()
{
    outColor = vec4(0.0);
    outCloseness = 0.0;

    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
            add(vec2(x, y) * 2.0, (x == 0 ? 0.25 : 0.125) * (y == 0 ? 0.25 : 0.125) * 2.0);
    }

    for(int y = -1; y <= 1; y += 2)
    {
        for(int x = -1; x <= 1; x += 2)
            add(vec2(x, y), 0.125);
    }
}
