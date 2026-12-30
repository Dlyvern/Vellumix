#ifndef VLX_LOCAL_EXPOSURE_GLSL
#define VLX_LOCAL_EXPOSURE_GLSL

#include "bindless.glsl"

const ivec2 k_sliceTiles = ivec2(8, 4);
const int k_sliceCount = 32;
const float k_darkestStop = -12.0;
const float k_brightestStop = 10.0;
const float k_middleGreyStop = -2.473931;
const float k_surroundingsShare = 0.5;
const float k_enoughPixels = 0.002;
const float k_mostLift = 4.0;

struct LocalExposure
{
    uint grid;
    uint surroundings;
    ivec2 cellCount;
    float highlightContrast;
    float shadowContrast;
    float detailStrength;
    uint showMap;
};

float findBrightness(vec3 color)
{
    float luminance = dot(max(color, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722));
    float stop = log2(clamp(luminance, exp2(k_darkestStop), exp2(k_brightestStop)));

    return (stop - k_darkestStop) / (k_brightestStop - k_darkestStop);
}

ivec2 sliceCorner(ivec2 cellCount, int slice)
{
    return ivec2(slice % k_sliceTiles.x, slice / k_sliceTiles.x) * cellCount;
}

vec2 readBrightnessSlice(LocalExposure local, vec2 uv, int slice)
{
    vec2 size = vec2(local.cellCount);
    vec2 position = vec2(sliceCorner(local.cellCount, slice)) + clamp(uv * size, vec2(0.5), size - 0.5);

    return textureLod(sampler2D(textures[local.grid], samplers[k_samplerLinearClamp]), position / (size * vec2(k_sliceTiles)), 0.0).rg;
}

float findAreaBrightness(LocalExposure local, vec2 uv, float brightness)
{
    float slice = brightness * float(k_sliceCount - 1);
    int lower = min(int(slice), k_sliceCount - 2);
    vec2 similar = mix(readBrightnessSlice(local, uv, lower), readBrightnessSlice(local, uv, lower + 1), slice - float(lower));
    float surroundings = textureLod(sampler2D(textures[local.surroundings], samplers[k_samplerLinearClamp]), uv, 0.0).r;

    if(similar.y <= 0.0)
        return surroundings;

    float known = smoothstep(0.0, k_enoughPixels, similar.y);
    return mix(surroundings, similar.x / similar.y, known * (1.0 - k_surroundingsShare));
}

float findStopChange(LocalExposure local, float brightness, float areaBrightness)
{
    float range = k_brightestStop - k_darkestStop;
    float area = k_darkestStop + areaBrightness * range;
    float aboveGrey = max(area - k_middleGreyStop, 0.0);
    float belowGrey = max(k_middleGreyStop - area, 0.0);
    float lift = k_mostLift * (1.0 - exp(-belowGrey / k_mostLift));
    float detail = (brightness - areaBrightness) * range;

    return lift * (1.0 - local.shadowContrast) - aboveGrey * (1.0 - local.highlightContrast) + detail * (local.detailStrength - 1.0);
}

vec3 applyLocalExposure(LocalExposure local, vec3 color, vec2 uv)
{
    float brightness = findBrightness(color);
    return color * exp2(findStopChange(local, brightness, findAreaBrightness(local, uv, brightness)));
}

vec3 showLocalExposure(LocalExposure local, vec3 color, vec2 uv)
{
    const vec3 k_darker = vec3(1.0, 0.4, 0.08);
    const vec3 k_brighter = vec3(0.12, 0.45, 1.0);

    float brightness = findBrightness(color);
    float area = findAreaBrightness(local, uv, brightness);
    float change = findStopChange(local, brightness, area);
    vec3 tint = mix(vec3(1.0), change < 0.0 ? k_darker : k_brighter, clamp(abs(change) * 0.5, 0.0, 1.0));

    return tint * smoothstep(0.1, 0.8, area);
}

#endif
