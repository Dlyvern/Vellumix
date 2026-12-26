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
    ReflectionData reflection;
} pc;

const int k_maxSteps = 256;
const float k_boundaryNudge = 0.01;
const float k_shortestLine = 1e-5;
const float k_backFacing = 0.2;
const float k_sunCosine = 0.9998;
const float k_maxColor = 65000.0;
const float k_leastProbability = 1e-4;

struct Hit
{
    bool found;
    ivec2 pixel;
    vec3 point;
};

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

Hit followRay(ReflectionData data, vec3 start, vec3 line)
{
    vec2 size = vec2(data.size);
    vec2 safeLine = vec2(abs(line.x) > k_shortestLine ? line.x : k_shortestLine, abs(line.y) > k_shortestLine ? line.y : k_shortestLine);
    vec2 perPixel = 1.0 / safeLine;
    ivec2 ahead = ivec2(greaterThan(safeLine, vec2(0.0)));
    vec2 nudge = (vec2(ahead) * 2.0 - 1.0) * k_boundaryNudge;

    vec2 toEdge = (vec2(ahead) * size - start.xy) * perPixel;
    float end = min(toEdge.x, toEdge.y);
    bool endsFar = false;

    if(line.z > 0.0 && (1.0 - start.z) / line.z < end)
    {
        end = (1.0 - start.z) / line.z;
        endsFar = true;
    }
    else if(line.z < 0.0)
        end = min(end, -start.z / line.z);

    ivec2 last = data.size - 1;
    float travelled = 0.5;
    uint level = 0u;

    for(int stepIndex = 0; stepIndex < k_maxSteps && travelled < end; ++stepIndex)
    {
        ivec2 cell = clamp(ivec2(start.xy + safeLine * travelled + nudge), ivec2(0), last) >> level;
        vec2 toBoundary = (vec2((cell + ahead) << level) - start.xy) * perPixel;
        float leave = min(min(toBoundary.x, toBoundary.y), end);
        vec2 solid = loadSolid(data, level, cell);
        float enterDepth = start.z + line.z * travelled;
        float leaveDepth = start.z + line.z * leave;

        if(max(enterDepth, leaveDepth) < solid.x || min(enterDepth, leaveDepth) > solid.y)
        {
            travelled = max(leave, travelled);
            level = min(level + 1u, k_reflectionLevels);
            continue;
        }

        if(enterDepth < solid.x)
            travelled = clamp((solid.x - start.z) / line.z, travelled, leave);
        else if(enterDepth > solid.y)
            travelled = clamp((solid.y - start.z) / line.z, travelled, leave);

        if(level == 0u)
            return Hit(true, cell, start + vec3(safeLine, line.z) * travelled);

        --level;
    }

    vec3 finish = start + vec3(safeLine, line.z) * end;
    ivec2 finishPixel = clamp(ivec2(finish.xy), ivec2(0), last);

    return Hit(endsFar && travelled >= end && loadSolid(data, 0u, finishPixel).x >= 1.0, finishPixel, finish);
}

void main()
{
    ReflectionData data = pc.reflection;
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

    vec3 line = vec3(data.projectionScale * (ray.xy * position.z - position.xy * ray.z) * 0.5 * vec2(data.size), -data.projectionDepth.y * ray.z);
    float longest = max(abs(line.x), abs(line.y));

    if(longest < k_shortestLine)
        return;

    Hit hit = followRay(data, vec3(vec2(pixel) + 0.5, surface.depth), line / longest);

    if(!hit.found)
        return;

    bool isSky = loadSolid(data, 0u, hit.pixel).x >= 1.0;

    if(isSky ? dot(toWorld(data, ray), data.sunDirection) > k_sunCosine : dot(loadNormal(data, hit.pixel), ray) > k_backFacing)
        return;

    vec3 color = loadPixel(data.colorTexture, hit.pixel).rgb;
    float range = isSky ? data.farthest : distance(cameraPosition(data, hit.point.xy, hit.point.z), position);

    outHit = vec4(min(color, vec3(k_maxColor)), max(range, 0.001));
}
