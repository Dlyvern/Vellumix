#ifndef VLX_REFLECTION_RESULT_GLSL
#define VLX_REFLECTION_RESULT_GLSL

#include "brdf.glsl"
#include "reflection_data.glsl"

const float k_resultPlaneTolerance = 0.01;
const float k_resultSharpness = 32.0;
const float k_resultLeastShare = 0.001;
const float k_resultLeastWeight = 1e-5;

vec3 loadMirrorShare(ScreenRayData data, ivec2 pixel)
{
    MirrorSurface surface = loadSurface(data, pixel);
    vec3 color = loadPixel(data.mirrorTexture, pixel).rgb;

    return findMirrorShare(color * color, surface.roughness, surface.normal, surface.view);
}

vec4 loadReflected(ScreenRayData data, ivec2 pixel)
{
    if(data.workStep == 1)
        return loadPixel(data.resultTexture, pixel);

    MirrorSurface surface = loadSurface(data, pixel);

    if(!surface.reflects)
        return vec4(0.0);

    ivec2 first = pixel / data.workStep;
    ivec2 last = workSize(data) - 1;
    vec2 part = vec2(pixel - first * data.workStep) / float(data.workStep);
    vec4 sum = vec4(0.0);
    float weightSum = 0.0;

    for(int index = 0; index < 4; ++index)
    {
        ivec2 corner = ivec2(index & 1, index >> 1);
        ivec2 texel = min(first + corner, last);
        MirrorSurface other = loadSurface(data, workPixel(data, texel));

        if(!other.reflects)
            continue;

        vec2 shares = mix(1.0 - part, part, vec2(corner));
        float away = dot(surface.normal, other.position - surface.position) / (k_resultPlaneTolerance * surface.position.z);
        float weight = (shares.x * shares.y + k_resultLeastShare) * exp(-away * away) * pow(clamp(dot(surface.normal, other.normal), 0.0, 1.0), k_resultSharpness);

        sum += loadPixel(data.resultTexture, texel) * weight;
        weightSum += weight;
    }

    return weightSum > k_resultLeastWeight ? sum / weightSum : vec4(0.0);
}

#endif
