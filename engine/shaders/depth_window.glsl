#ifndef VLX_DEPTH_WINDOW_GLSL
#define VLX_DEPTH_WINDOW_GLSL

#include "depth_plane.glsl"

const int k_windowReach = 2;
const int k_windowWidth = 6;

float depthWindow[k_windowWidth * k_windowWidth];

void loadDepthWindow(ScreenRayData data, ivec2 pixel)
{
    for(int y = 0; y < k_windowWidth; y += 2)
    {
        for(int x = 0; x < k_windowWidth; x += 2)
        {
            vec2 corner = vec2(pixel - k_windowReach + ivec2(x, y) + 1);
            vec4 depths = textureGather(sampler2D(textures[data.depthTexture], samplers[k_samplerNearestClamp]), corner / vec2(data.size));
            int first = y * k_windowWidth + x;

            depthWindow[first] = depths.w;
            depthWindow[first + 1] = depths.z;
            depthWindow[first + k_windowWidth] = depths.x;
            depthWindow[first + k_windowWidth + 1] = depths.y;
        }
    }
}

float windowDepth(ivec2 offset)
{
    return depthWindow[(offset.y + k_windowReach) * k_windowWidth + offset.x + k_windowReach];
}

vec2 windowSlope(ScreenRayData data, ivec2 pixel)
{
    float across[5];
    float along[5];

    for(int i = 0; i < 5; ++i)
    {
        across[i] = windowDepth(ivec2(i - k_windowReach, 0));
        along[i] = windowDepth(ivec2(0, i - k_windowReach));
    }

    return vec2(chooseStep(data, pixel, ivec2(1, 0), across), chooseStep(data, pixel, ivec2(0, 1), along));
}

float patternWeight(ScreenRayData data, ivec2 pixel, ivec2 offset, float depth, vec2 slope, float tolerance)
{
    ivec2 texel = pixel + offset;

    if(any(lessThan(texel, ivec2(0))) || any(greaterThanEqual(texel, data.size)))
        return 0.0;

    float expected = min(depth + dot(slope, vec2(offset)), 1.0);
    float difference = distanceFromDepth(data, windowDepth(offset)) - distanceFromDepth(data, expected);
    float weight = clamp(1.0 - abs(difference) / tolerance, 0.0, 1.0);

    return weight * (abs(offset.x) == 2 ? 0.5 : 1.0) * (abs(offset.y) == 2 ? 0.5 : 1.0);
}

#endif
