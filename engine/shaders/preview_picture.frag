#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"
#include "tonemap.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint colorTexture;
    uint curve;
} pc;

const int k_samplesPerSide = 2;

void main()
{
    ivec2 corner = ivec2(gl_FragCoord.xy) * k_samplesPerSide;
    vec3 sum = vec3(0.0);

    for(int y = 0; y < k_samplesPerSide; ++y)
    {
        for(int x = 0; x < k_samplesPerSide; ++x)
            sum += applyCurve(texelFetch(sampler2D(textures[pc.colorTexture], samplers[k_samplerNearestClamp]), corner + ivec2(x, y), 0).rgb, pc.curve);
    }

    outColor = vec4(dither(sum / float(k_samplesPerSide * k_samplesPerSide), uvec2(gl_FragCoord.xy)), 1.0);
}
