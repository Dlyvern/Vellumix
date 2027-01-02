#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out float outDepth;

layout(push_constant) uniform PushConstants
{
    ivec2 pixel;
    uint depthTexture;
} pc;

void main()
{
    const int k_middle = 2;
    const int k_spacing = 4;
    const float k_nothing = 1.0;

    ivec2 place = ivec2(gl_FragCoord.xy);
    int distance = (place.x - k_middle) * k_spacing;
    ivec2 pixel = pc.pixel + (place.y == 0 ? ivec2(distance, 0) : ivec2(0, distance));
    ivec2 size = textureSize(sampler2D(textures[pc.depthTexture], samplers[k_samplerNearestClamp]), 0);

    if(any(lessThan(pixel, ivec2(0))) || any(greaterThanEqual(pixel, size)))
    {
        outDepth = k_nothing;
        return;
    }

    outDepth = texelFetch(sampler2D(textures[pc.depthTexture], samplers[k_samplerNearestClamp]), pixel, 0).r;
}
