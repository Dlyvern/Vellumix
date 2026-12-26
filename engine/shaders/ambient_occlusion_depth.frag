#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "ambient_occlusion.glsl"

layout(location = 0) out float outDepth;

layout(push_constant) uniform PushConstants
{
    OcclusionData occlusion;
    uint level;
} pc;

const float k_mergeReach = 0.75;

float loadFiner(ivec2 texel)
{
    uint finer = pc.level - 1u;
    ivec2 last = textureSize(sampler2D(textures[pc.occlusion.levels[finer]], samplers[k_samplerNearestClamp]), 0) - 1;

    return loadDepth(pc.occlusion, finer, min(texel, last));
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);

    if(pc.level == 0u)
    {
        float depth = texelFetch(sampler2D(textures[pc.occlusion.depthTexture], samplers[k_samplerNearestClamp]), pixel, 0).r;
        outDepth = pc.occlusion.projectionDepth.y / (depth + pc.occlusion.projectionDepth.x);
        return;
    }

    ivec2 first = pixel * 2;
    vec4 depths = vec4(loadFiner(first), loadFiner(first + ivec2(1, 0)), loadFiner(first + ivec2(0, 1)), loadFiner(first + ivec2(1, 1)));
    float farthest = max(max(depths.x, depths.y), max(depths.z, depths.w));
    float reach = pc.occlusion.radius * k_mergeReach;
    vec4 weights = clamp((reach - (farthest - depths)) / (reach * k_occlusionFalloff), vec4(0.0), vec4(1.0));

    outDepth = dot(depths, weights) / dot(weights, vec4(1.0));
}
