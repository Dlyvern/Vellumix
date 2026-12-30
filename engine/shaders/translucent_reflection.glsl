#ifndef VLX_TRANSLUCENT_REFLECTION_GLSL
#define VLX_TRANSLUCENT_REFLECTION_GLSL

#include "scene_data.glsl"
#include "screen_rays.glsl"

const uint k_reflectionTaps = 16u;
const float k_roughestReflection = 0.5;
const float k_widestReflection = 48.0;
const float k_reflectionEdge = 0.1;
const float k_reflectedBackside = 0.2;
const float k_reflectedSunCosine = 0.9998;

vec3 loadReflectedColor(ScreenRayData data, vec2 place, float size)
{
    vec2 texel = 1.0 / vec2(data.size);

    if(size <= 1.5)
        return textureLod(sampler2D(textures[data.colorTexture], samplers[k_samplerLinearClamp]), place * texel, 0.0).rgb;

    vec3 sum = vec3(0.0);
    float total = 0.0;

    for(uint i = 0u; i < k_reflectionTaps; ++i)
    {
        vec2 tap = place + spiralOffset(i, k_reflectionTaps, 0.0) * 0.5 * min(size, k_widestReflection);
        vec3 color = textureLod(sampler2D(textures[data.colorTexture], samplers[k_samplerLinearClamp]), tap * texel, 0.0).rgb;
        float weight = 1.0 / (1.0 + max(color.r, max(color.g, color.b)));
        sum += color * weight;
        total += weight;
    }

    return sum / total;
}

vec4 findScreenReflection(SceneData scene, vec3 position, vec3 view, vec3 normal, vec3 geometricNormal, float roughness, float turnPerPixel)
{
    if(scene.rays == uvec2(0u))
        return vec4(0.0);

    ScreenRayData data = ScreenRayData(scene.rays);
    vec3 ray = reflect(-view, normal);
    float roughest = min(k_roughestReflection, data.maxRoughness);
    float share = 1.0 - smoothstep(0.5 * roughest, roughest, roughness);

    if(share <= 0.0 || dot(ray, geometricNormal) <= 0.0)
        return vec4(0.0);

    vec3 start = toCamera(data, position - scene.cameraPosition);
    vec3 direction = toCamera(data, ray);
    ScreenHit hit = followRay(data, ivec2(gl_FragCoord.xy), gl_FragCoord.z, start, direction);

    if(!hit.found)
        return vec4(0.0);

    bool isSky = loadPixel(data.depthTexture, hit.pixel).r >= 1.0;

    if(isSky ? dot(ray, data.sunDirection) > k_reflectedSunCosine : dot(loadNormal(data, hit.pixel), direction) > k_reflectedBackside)
        return vec4(0.0);

    vec2 uv = hit.point.xy / vec2(data.size);
    vec2 inside = smoothstep(vec2(0.0), vec2(k_reflectionEdge), min(uv, 1.0 - uv));
    share *= inside.x * inside.y;

    vec3 reached = cameraPosition(data, hit.point.xy, hit.point.z);
    float away = isSky ? 1.0 : distance(reached, start) / reached.z;
    float pixelsPerRadian = 0.5 * float(data.size.y) * abs(data.projectionScale.y);
    float size = 2.0 * (roughness * roughness + turnPerPixel) * away * pixelsPerRadian;

    return vec4(loadReflectedColor(data, hit.point.xy, size) * share, share);
}

#endif
