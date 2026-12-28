#ifndef VLX_BOUNCED_LIGHT_GLSL
#define VLX_BOUNCED_LIGHT_GLSL

#include "screen_rays.glsl"

const float k_darkestDiffuse = 0.05;
const float k_pointPlaneTolerance = 0.01;
const float k_resultSharpness = 8.0;
const float k_resultLeastShare = 0.001;
const float k_resultLeastWeight = 1e-5;

const vec4 k_receivesNothing = vec4(0.0, 0.0, 0.0, -1.0);

struct LitPoint
{
    float depth;
    vec3 position;
    vec3 normal;
};

bool receivesLight(ScreenRayData data, ivec2 pixel, float depth)
{
    return depth < 1.0 && any(greaterThan(loadPixel(data.diffuseTexture, pixel).rgb, vec3(k_darkestDiffuse)));
}

LitPoint loadPoint(ScreenRayData data, ivec2 pixel)
{
    LitPoint point;
    point.depth = loadPixel(data.depthTexture, pixel).r;
    point.position = cameraPosition(data, vec2(pixel) + 0.5, point.depth);
    point.normal = loadNormal(data, pixel);

    return point;
}

float likeness(LitPoint point, LitPoint other, float sharpness)
{
    float away = dot(point.normal, other.position - point.position) / (k_pointPlaneTolerance * point.position.z);
    return exp(-away * away) * pow(clamp(dot(point.normal, other.normal), 0.0, 1.0), sharpness);
}

vec4 loadBounced(ScreenRayData data, ivec2 pixel)
{
    if(data.workStep == 1)
    {
        vec4 light = loadPixel(data.resultTexture, pixel);
        return light.a < 0.0 ? vec4(0.0) : light;
    }

    LitPoint point = loadPoint(data, pixel);

    if(!receivesLight(data, pixel, point.depth))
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
        vec4 light = loadPixel(data.resultTexture, texel);

        if(light.a < 0.0)
            continue;

        vec2 shares = mix(1.0 - part, part, vec2(corner));
        float weight = (shares.x * shares.y + k_resultLeastShare) * likeness(point, loadPoint(data, workPixel(data, texel)), k_resultSharpness);

        sum += light * weight;
        weightSum += weight;
    }

    return weightSum > k_resultLeastWeight ? sum / weightSum : vec4(0.0);
}

#endif
