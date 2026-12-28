#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "brdf.glsl"
#include "constants.glsl"
#include "fog_ray.glsl"
#include "reflection_data.glsl"
#include "taa.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out float outLength;

layout(push_constant) uniform PushConstants
{
    ScreenRayData reflection;
    FogData fog;
    uint hasFog;
} pc;

const uint k_rayCount = 9u;
const float k_smallestRadius = 1.0;
const float k_widestRadius = 10.0;
const float k_referenceHeight = 1080.0;
const float k_planeTolerance = 0.02;
const float k_highestWeight = 4.0;
const float k_edgeWidth = 0.1;

float fadeAtEdges(ScreenRayData data, vec3 position)
{
    vec2 uv = position.xy * data.projectionScale / position.z * 0.5 + 0.5;
    vec2 inside = smoothstep(vec2(0.0), vec2(k_edgeWidth), min(uv, 1.0 - uv));

    return inside.x * inside.y;
}

void main()
{
    ScreenRayData data = pc.reflection;
    ivec2 pixel = workPixel(data, ivec2(gl_FragCoord.xy));
    MirrorSurface surface = loadSurface(data, pixel);

    outColor = vec4(0.0);
    outLength = k_nothingKnown;

    if(!surface.reflects)
        return;

    float NdotV = max(dot(surface.normal, surface.view), 1e-4);
    float radius = mix(k_smallestRadius + 0.5 * float(data.rayStep), k_widestRadius, surface.softness) * float(data.size.y) / k_referenceHeight;
    vec2 noise = chooseNoise(uvec2(pixel + data.size), data.frame);
    float turn = noise.x * 2.0 * k_pi;

    vec3 color = vec3(0.0);
    float nearness = 0.0;
    float hitWeight = 0.0;
    float weightSum = 0.0;

    for(uint index = 0u; index < k_rayCount; ++index)
    {
        ivec2 neighbour = index == 0u ? pixel : pixel + ivec2(round(spiralOffset(index, k_rayCount, turn) * radius));

        if(any(lessThan(neighbour, ivec2(0))) || any(greaterThanEqual(neighbour, data.size)))
            continue;

        ivec2 texel = neighbour / data.rayStep;
        vec4 ray = loadPixel(data.rayTexture, texel);

        if(ray.w <= 0.0)
            continue;

        neighbour = rayPixel(data, texel);

        vec3 start = cameraPosition(data, vec2(neighbour) + 0.5, loadPixel(data.depthTexture, neighbour).r);

        if(abs(dot(surface.normal, start - surface.position)) > k_planeTolerance * surface.position.z)
            continue;

        vec4 hit = loadPixel(data.hitTexture, texel);
        vec3 direction = normalize(hit.a > 0.0 ? start + ray.xyz * hit.a - surface.position : ray.xyz);
        float NdotL = dot(surface.normal, direction);

        if(NdotL <= 0.0)
            continue;

        float NdotH = clamp(dot(surface.normal, normalize(surface.view + direction)), 0.0, 1.0);
        float reflected = distributionGgx(NdotH, surface.alpha) * visibilitySmithGgxCorrelated(NdotV, NdotL, surface.alpha) * NdotL;
        float weight = min(reflected / ray.w, k_highestWeight);

        weightSum += weight;

        if(hit.a <= 0.0)
            continue;

        weight *= fadeAtEdges(data, start + ray.xyz * hit.a);

        color += compress(hit.rgb) * weight;
        nearness += weight / hit.a;
        hitWeight += weight;
    }

    if(weightSum <= 0.0)
        return;

    outLength = 0.0;

    if(hitWeight <= 0.0)
        return;

    float coverage = hitWeight / weightSum;

    color = expand(color / hitWeight);
    outLength = hitWeight / nearness;

    if(pc.hasFog != 0u)
    {
        vec3 start = pc.fog.scene.cameraPosition + toWorld(data, surface.position);
        vec4 fog = fogAlongRay(pc.fog, start, toWorld(data, reflect(-surface.view, surface.normal)), outLength, noise.y);
        color = color * (1.0 - fog.a) + fog.rgb;
    }

    outColor = vec4(color * coverage, coverage);
}
