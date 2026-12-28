#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "bounced_light.glsl"
#include "constants.glsl"

layout(location = 0) out vec4 outLight;
layout(location = 1) out float outLength;

layout(push_constant) uniform PushConstants
{
    ScreenRayData rays;
} pc;

const uint k_rayCount = 9u;
const float k_radius = 3.0;
const float k_referenceHeight = 1080.0;
const float k_sharpness = 8.0;

void main()
{
    ScreenRayData data = pc.rays;
    ivec2 pixel = workPixel(data, ivec2(gl_FragCoord.xy));
    LitPoint point = loadPoint(data, pixel);

    outLight = vec4(0.0);
    outLength = k_nothingKnown;

    if(!receivesLight(data, pixel, point.depth))
        return;

    float radius = k_radius * float(data.rayStep) * max(float(data.size.y) / k_referenceHeight, 0.5);
    float turn = chooseNoise(uvec2(pixel + data.size), data.frame).x * 2.0 * k_pi;

    vec4 light = vec4(0.0);
    float nearness = 0.0;
    float hitWeight = 0.0;
    float weightSum = 0.0;

    for(uint index = 0u; index < k_rayCount; ++index)
    {
        ivec2 neighbour = index == 0u ? pixel : pixel + ivec2(round(spiralOffset(index, k_rayCount, turn) * radius));

        if(any(lessThan(neighbour, ivec2(0))) || any(greaterThanEqual(neighbour, data.size)))
            continue;

        ivec2 texel = neighbour / data.rayStep;
        float hitLength = loadPixel(data.rayTexture, texel).r;

        if(hitLength < 0.0)
            continue;

        float weight = likeness(point, loadPoint(data, rayPixel(data, texel)), k_sharpness);

        weightSum += weight;

        if(hitLength <= 0.0)
            continue;

        light += loadPixel(data.hitTexture, texel) * weight;
        nearness += weight / hitLength;
        hitWeight += weight;
    }

    if(weightSum <= k_resultLeastWeight)
        return;

    outLight = light / weightSum;
    outLength = hitWeight > 0.0 ? hitWeight / nearness : 0.0;
}
