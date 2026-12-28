#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "brdf.glsl"
#include "constants.glsl"
#include "reflection_data.glsl"

layout(location = 0) out vec4 outHit;
layout(location = 1) out vec4 outRay;

layout(push_constant) uniform PushConstants
{
    ScreenRayData reflection;
} pc;

const float k_backFacing = 0.2;
const float k_sunCosine = 0.9998;
const float k_maxColor = 65000.0;
const float k_leastProbability = 1e-4;

mat3 makeBasis(vec3 n)
{
    float side = n.z >= 0.0 ? 1.0 : -1.0;
    float a = -1.0 / (side + n.z);
    float b = n.x * n.y * a;

    return mat3(vec3(1.0 + side * n.x * n.x * a, side * b, -side * n.x), vec3(b, side + n.y * n.y * a, -n.y), n);
}

vec3 chooseRay(vec3 view, vec3 normal, float alpha, vec2 noise)
{
    mat3 basis = makeBasis(normal);
    vec3 local = view * basis;
    vec3 stretched = normalize(vec3(local.xy * alpha, max(local.z, 1e-4)));

    float angle = 2.0 * k_pi * noise.x;
    float height = (1.0 - noise.y) * (1.0 + stretched.z) - stretched.z;
    float radius = sqrt(clamp(1.0 - height * height, 0.0, 1.0));
    vec3 bent = vec3(radius * cos(angle), radius * sin(angle), height) + stretched;
    vec3 facet = basis * normalize(vec3(bent.xy * alpha, max(bent.z, 1e-6)));
    vec3 ray = reflect(-view, facet);

    return dot(ray, normal) > 0.0 ? ray : reflect(-view, normal);
}

void main()
{
    ScreenRayData data = pc.reflection;
    ivec2 pixel = rayPixel(data, ivec2(gl_FragCoord.xy));
    MirrorSurface surface = loadSurface(data, pixel);

    outHit = vec4(0.0);
    outRay = vec4(0.0);

    if(!surface.reflects)
        return;

    vec3 position = surface.position;
    vec3 ray = chooseRay(surface.view, surface.normal, surface.alpha, chooseNoise(uvec2(pixel), data.frame));

    if(dot(ray, surface.normal) <= 0.0)
        return;

    float NdotV = max(dot(surface.normal, surface.view), 1e-4);
    float NdotH = clamp(dot(surface.normal, normalize(surface.view + ray)), 0.0, 1.0);
    outRay = vec4(ray, clamp(visibleNormalProbability(NdotV, NdotH, surface.alpha), k_leastProbability, k_maxColor));

    ScreenHit hit = followRay(data, pixel, surface.depth, position, ray);

    if(!hit.found)
        return;

    bool isSky = loadPixel(data.depthTexture, hit.pixel).r >= 1.0;

    if(isSky ? dot(toWorld(data, ray), data.sunDirection) > k_sunCosine : dot(loadNormal(data, hit.pixel), ray) > k_backFacing)
        return;

    vec3 color = loadPixel(data.colorTexture, hit.pixel).rgb;
    float range = isSky ? data.farthest : distance(cameraPosition(data, hit.point.xy, hit.point.z), position);

    outHit = vec4(min(color, vec3(k_maxColor)), max(range, 0.001));
}
