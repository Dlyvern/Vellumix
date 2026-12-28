#ifndef VLX_DEPTH_PLANE_GLSL
#define VLX_DEPTH_PLANE_GLSL

#include "screen_rays.glsl"

const float k_unusableStep = 1e9;

float loadDepth(ScreenRayData data, ivec2 pixel)
{
    return loadPixel(data.depthTexture, clamp(pixel, ivec2(0), data.size - 1)).r;
}

float chooseStep(ScreenRayData data, ivec2 pixel, ivec2 axis, float depths[5])
{
    float errorBefore = abs(2.0 * depths[1] - depths[0] - depths[2]);
    float errorAfter = abs(2.0 * depths[3] - depths[4] - depths[2]);

    if(any(lessThan(pixel - axis * 2, ivec2(0))))
        errorBefore = k_unusableStep;

    if(any(greaterThanEqual(pixel + axis * 2, data.size)))
        errorAfter = k_unusableStep;

    return errorBefore < errorAfter ? depths[2] - depths[1] : depths[3] - depths[2];
}

float depthStep(ScreenRayData data, ivec2 pixel, float depth, ivec2 axis)
{
    return chooseStep(data, pixel, axis, float[5](
        loadDepth(data, pixel - axis * 2),
        loadDepth(data, pixel - axis),
        depth,
        loadDepth(data, pixel + axis),
        loadDepth(data, pixel + axis * 2)));
}

vec2 depthSlope(ScreenRayData data, ivec2 pixel, float depth)
{
    return vec2(depthStep(data, pixel, depth, ivec2(1, 0)), depthStep(data, pixel, depth, ivec2(0, 1)));
}

vec3 surfaceNormal(ScreenRayData data, ivec2 pixel, vec3 position, float depth)
{
    vec2 center = vec2(pixel) + 0.5;
    vec2 slope = depthSlope(data, pixel, depth);
    vec3 across = cameraPosition(data, center + vec2(1.0, 0.0), depth + slope.x) - position;
    vec3 along = cameraPosition(data, center + vec2(0.0, 1.0), depth + slope.y) - position;
    vec3 normal = normalize(cross(across, along));

    return dot(normal, position) > 0.0 ? -normal : normal;
}

float patternNumber(ivec2 pixel)
{
    return float((((pixel.x + pixel.y) & 3) << 2) + (pixel.x & 3));
}

#endif
