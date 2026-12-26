#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint source;
    uint damp;
    vec2 sourceTexel;
    vec2 targetTexel;
} pc;

const float k_maxColor = 65000.0;

vec3 fetch(vec2 uv, float x, float y)
{
    vec3 color = textureLod(sampler2D(textures[pc.source], samplers[k_samplerLinearClamp]), uv + vec2(x, y) * pc.sourceTexel, 0.0).rgb;
    return min(max(color, vec3(0.0)), vec3(k_maxColor));
}

vec4 weigh(vec3 color, float weight)
{
    if(pc.damp != 0u)
        weight /= 1.0 + dot(color, vec3(0.2126, 0.7152, 0.0722));

    return vec4(color * weight, weight);
}

void main()
{
    vec2 uv = gl_FragCoord.xy * pc.targetTexel;

    vec3 a = fetch(uv, -2.0, -2.0);
    vec3 b = fetch(uv, 0.0, -2.0);
    vec3 c = fetch(uv, 2.0, -2.0);
    vec3 d = fetch(uv, -2.0, 0.0);
    vec3 e = fetch(uv, 0.0, 0.0);
    vec3 f = fetch(uv, 2.0, 0.0);
    vec3 g = fetch(uv, -2.0, 2.0);
    vec3 h = fetch(uv, 0.0, 2.0);
    vec3 i = fetch(uv, 2.0, 2.0);
    vec3 j = fetch(uv, -1.0, -1.0);
    vec3 k = fetch(uv, 1.0, -1.0);
    vec3 l = fetch(uv, -1.0, 1.0);
    vec3 m = fetch(uv, 1.0, 1.0);

    vec4 sum = weigh((j + k + l + m) * 0.25, 0.5);
    sum += weigh((a + b + d + e) * 0.25, 0.125);
    sum += weigh((b + c + e + f) * 0.25, 0.125);
    sum += weigh((d + e + g + h) * 0.25, 0.125);
    sum += weigh((e + f + h + i) * 0.25, 0.125);

    outColor = vec4(sum.rgb / sum.a, 1.0);
}
