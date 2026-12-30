#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "background_blur.glsl"
#include "bindless.glsl"
#include "constants.glsl"

const int k_levelCount = 10;
const int k_ringTaps = 8;
const int k_sliceCount = 8;
const float k_smallestBlur = 0.25;
const float k_widestBlur = 900.0;
const float k_reach = 2.8;

layout(location = 0, index = 0) out vec4 outColor;
layout(location = 0, index = 1) out vec4 outPassed;

layout(push_constant) uniform PushConstants
{
    vec2 texelSize;
    float pixelsPerRadian;
    uint scatterTexture;
    uint colorTextures[k_levelCount];
    uint closenessTextures[k_levelCount];
} pc;

struct Slice
{
    vec4 hit;
    float passing;
    float weight;
};

void addTap(inout Slice slices[k_sliceCount], vec2 uv, int level, Scatter scatter, float octavesPerSlice)
{
    vec4 color = textureLod(sampler2D(textures[nonuniformEXT(pc.colorTextures[level])], samplers[k_samplerLinearClamp]), uv, 0.0);

    if(color.a <= 0.0)
        return;

    float closeness = textureLod(sampler2D(textures[nonuniformEXT(pc.closenessTextures[level])], samplers[k_samplerLinearClamp]), uv, 0.0).r / color.a;
    float blur = max(spreadAt(scatter, closeness), k_smallestBlur);
    float place = clamp(log2(blur / k_smallestBlur) / octavesPerSlice, 0.0, float(k_sliceCount - 1));

    for(int i = 0; i < k_sliceCount; ++i)
    {
        slices[i].hit += color * slices[i].weight * max(1.0 - abs(place - float(i)), 0.0);
        slices[i].passing += color.a * slices[i].weight * clamp(place - float(i), 0.0, 1.0);
    }
}

void main()
{
    vec3 packedScatter = texelFetch(sampler2D(textures[pc.scatterTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).rgb;

    if(packedScatter.x <= 0.0)
        discard;

    vec2 uv = gl_FragCoord.xy * pc.texelSize;
    Scatter scatter = unpackScatter(packedScatter);
    scatter.spread = min(scatter.spread * pc.pixelsPerRadian, k_widestBlur);

    if(scatter.spread <= k_smallestBlur * 1.01)
        discard;

    float octavesPerSlice = log2(scatter.spread / k_smallestBlur) / float(k_sliceCount - 1);
    Slice slices[k_sliceCount];

    for(int i = 0; i < k_sliceCount; ++i)
        slices[i] = Slice(vec4(0.0), 0.0, 0.5 * k_pi);

    addTap(slices, uv, 0, scatter, octavesPerSlice);

    float distance = 1.0;

    for(int ring = 0; distance < scatter.spread * k_reach; ++ring)
    {
        float area = 1.5 * k_pi * distance * distance / float(k_ringTaps);

        for(int i = 0; i < k_sliceCount; ++i)
        {
            float blur = k_smallestBlur * exp2(float(i) * octavesPerSlice);

            slices[i].weight = area * exp(-0.5 * distance * distance / (blur * blur));
        }

        int level = clamp(ring - 1, 0, k_levelCount - 1);

        for(int i = 0; i < k_ringTaps; ++i)
        {
            float angle = (float(i) + 0.5 * float(ring % 2)) * 2.0 * k_pi / float(k_ringTaps);

            addTap(slices, uv + vec2(cos(angle), sin(angle)) * distance * pc.texelSize, level, scatter, octavesPerSlice);
        }

        distance *= 2.0;
    }

    vec3 light = vec3(0.0);
    float open = 1.0;

    for(int i = 0; i < k_sliceCount; ++i)
    {
        vec4 hit = slices[i].hit;

        if(hit.a <= 0.0)
            continue;

        float covered = hit.a / (hit.a + slices[i].passing);

        light += hit.rgb / hit.a * covered * open;
        open *= 1.0 - covered;
    }

    if(open >= 1.0)
        discard;

    outColor = vec4(light / (1.0 - open), 1.0);
    outPassed = vec4(0.0);
}
