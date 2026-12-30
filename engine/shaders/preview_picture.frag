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
    float covered = 0.0;

    for(int y = 0; y < k_samplesPerSide; ++y)
    {
        for(int x = 0; x < k_samplesPerSide; ++x)
        {
            vec4 color = texelFetch(sampler2D(textures[pc.colorTexture], samplers[k_samplerNearestClamp]), corner + ivec2(x, y), 0);
            sum += applyCurve(color.rgb, pc.curve) * color.a;
            covered += color.a;
        }
    }

    if(covered == 0.0)
    {
        outColor = vec4(0.0);
        return;
    }

    outColor = vec4(dither(sum / covered, uvec2(gl_FragCoord.xy)), covered / float(k_samplesPerSide * k_samplesPerSide));
}
