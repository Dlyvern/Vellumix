#ifndef VLX_SCREEN_HISTORY_GLSL
#define VLX_SCREEN_HISTORY_GLSL

#include "screen_rays.glsl"

const float k_historyPlaneTolerance = 0.02;

vec2 toTexels(ScreenRayData data, vec2 position)
{
    return (position - 0.5) / float(data.workStep) + 0.5;
}

bool wasOnPlane(ScreenRayData data, vec3 planePosition, vec3 normal, ivec2 texel, float range)
{
    if(range <= 0.0)
        return false;

    vec2 ndc = (vec2(workPixel(data, texel)) + 0.5) / vec2(data.size) * 2.0 - 1.0;
    vec3 position = (data.cameraFromPrevious * vec4(ndc * range / data.projectionScale, range, 1.0)).xyz;

    return abs(dot(normal, position - planePosition)) < k_historyPlaneTolerance * planePosition.z;
}

#endif
