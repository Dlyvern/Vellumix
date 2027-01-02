#version 460

#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"
#include "color_grading.glsl"
#include "local_exposure.glsl"
#include "tonemap.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint inputTexture;
    uint curve;
    uint writeLuma;
    LocalExposure localExposure;
    ColorGrading colorGrading;
} pc;

vec3 develop(vec3 hdr)
{
    if(pc.localExposure.grid == k_noTexture)
        return applyCurve(gradeColor(pc.colorGrading, hdr), pc.curve);

    vec2 uv = gl_FragCoord.xy / vec2(textureSize(sampler2D(textures[pc.inputTexture], samplers[k_samplerNearestClamp]), 0));

    if(pc.localExposure.showMap != 0u)
        return showLocalExposure(pc.localExposure, hdr, uv);

    return applyCurve(gradeColor(pc.colorGrading, applyLocalExposure(pc.localExposure, hdr, uv)), pc.curve);
}

void main()
{
    vec3 hdr = texelFetch(sampler2D(textures[pc.inputTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).rgb;
    vec3 mapped = develop(hdr);

    float alpha = pc.writeLuma != 0u ? linearToSrgb(dot(mapped, vec3(0.2126, 0.7152, 0.0722))) : 1.0;
    outColor = vec4(dither(mapped, uvec2(gl_FragCoord.xy)), alpha);
}
