#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"
#include "tonemap.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint inputTexture;
    uint curve;
    uint writeLuma;
} pc;

void main()
{
    vec3 hdr = texelFetch(sampler2D(textures[pc.inputTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).rgb;
    vec3 mapped = applyCurve(hdr, pc.curve);

    float alpha = pc.writeLuma != 0u ? linearToSrgb(dot(mapped, vec3(0.2126, 0.7152, 0.0722))) : 1.0;
    outColor = vec4(dither(mapped, uvec2(gl_FragCoord.xy)), alpha);
}
