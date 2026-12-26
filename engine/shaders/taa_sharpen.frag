#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require

#include "bindless.glsl"
#include "taa.glsl"

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    uint historyTexture;
    float sharpness;
} pc;

const float k_strength = 2.0;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    ivec2 lastPixel = textureSize(textures[pc.historyTexture], 0) - 1;
    vec4 history = texelFetch(textures[pc.historyTexture], pixel, 0);

    if(history.a <= 0.0 || pc.sharpness <= 0.0)
    {
        outColor = vec4(history.rgb, history.a > 0.0 ? 1.0 : 0.0);
        return;
    }

    vec3 center = sqrt(compress(history.rgb));
    vec3 lowest = center;
    vec3 highest = center;
    vec3 around = vec3(0.0);

    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            if(x == 0 && y == 0)
                continue;

            ivec2 neighbour = clamp(pixel + ivec2(x, y), ivec2(0), lastPixel);
            vec3 color = sqrt(compress(texelFetch(textures[pc.historyTexture], neighbour, 0).rgb));

            lowest = min(lowest, color);
            highest = max(highest, color);

            if(x == 0 || y == 0)
                around += color * 0.25;
        }
    }

    vec3 sharpened = clamp(center + (center - around) * (pc.sharpness * k_strength), lowest, highest);

    outColor = vec4(expand(sharpened * sharpened), 1.0);
}
