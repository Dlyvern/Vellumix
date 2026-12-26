#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint source;
    float weight;
    vec2 sourceTexel;
    vec2 targetTexel;
} pc;

vec3 fetch(vec2 uv, float x, float y)
{
    return textureLod(sampler2D(textures[pc.source], samplers[k_samplerLinearClamp]), uv + vec2(x, y) * pc.sourceTexel, 0.0).rgb;
}

void main()
{
    vec2 uv = gl_FragCoord.xy * pc.targetTexel;

    vec3 color = fetch(uv, 0.0, 0.0) * 4.0;
    color += (fetch(uv, -1.0, 0.0) + fetch(uv, 1.0, 0.0) + fetch(uv, 0.0, -1.0) + fetch(uv, 0.0, 1.0)) * 2.0;
    color += fetch(uv, -1.0, -1.0) + fetch(uv, 1.0, -1.0) + fetch(uv, -1.0, 1.0) + fetch(uv, 1.0, 1.0);

    outColor = vec4(color / 16.0 * pc.weight, pc.weight);
}
