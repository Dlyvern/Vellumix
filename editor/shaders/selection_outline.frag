#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require

#include "bindless.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    vec4 color;
    uint maskTexture;
    int width;
} pc;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    ivec2 last = textureSize(sampler2D(textures[pc.maskTexture], samplers[k_samplerNearestClamp]), 0) - 1;

    if(texelFetch(sampler2D(textures[pc.maskTexture], samplers[k_samplerNearestClamp]), pixel, 0).r > 0.5)
        discard;

    int radiusSquared = pc.width * pc.width;

    for(int y = -pc.width; y <= pc.width; ++y)
    {
        for(int x = -pc.width; x <= pc.width; ++x)
        {
            if(x * x + y * y > radiusSquared)
                continue;

            ivec2 neighbour = clamp(pixel + ivec2(x, y), ivec2(0), last);

            if(texelFetch(sampler2D(textures[pc.maskTexture], samplers[k_samplerNearestClamp]), neighbour, 0).r > 0.5)
            {
                outColor = pc.color;
                return;
            }
        }
    }

    discard;
}
