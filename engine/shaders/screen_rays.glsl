#ifndef VLX_SCREEN_RAYS_GLSL
#define VLX_SCREEN_RAYS_GLSL

#include "bindless.glsl"
#include "octahedral.glsl"

const uint k_rayLevels = 6u;
const float k_nothingKnown = -1.0;
const float k_goldenAngle = 2.39996323;
const int k_maxRaySteps = 256;
const float k_boundaryNudge = 0.01;
const float k_shortestLine = 1e-5;

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ScreenRayData
{
    mat4 previousFromCamera;
    mat4 cameraFromPrevious;
    vec3 cameraRight;
    float thickness;
    vec3 cameraUp;
    float thicknessShare;
    vec3 cameraForward;
    float maxRoughness;
    vec3 sunDirection;
    float farthest;
    vec2 projectionScale;
    vec2 projectionDepth;
    vec2 jitter;
    ivec2 size;
    ivec2 rayOffset;
    int rayStep;
    int workStep;
    uint frame;
    float historyScale;
    uint depthTexture;
    uint colorTexture;
    uint normalTexture;
    uint motionTexture;
    uint mirrorTexture;
    uint diffuseTexture;
    uint softLightTexture;
    uint hitTexture;
    uint rayTexture;
    uint resultTexture;
    uint lengthTexture;
    uint oldHistoryTexture;
    uint oldSurfaceTexture;
    uint newHistoryTexture;
    uint newSurfaceTexture;
    uint levels[k_rayLevels];
};

struct ScreenHit
{
    bool found;
    ivec2 pixel;
    vec3 point;
};

vec4 loadPixel(uint index, ivec2 pixel)
{
    return texelFetch(sampler2D(textures[index], samplers[k_samplerNearestClamp]), pixel, 0);
}

float distanceFromDepth(ScreenRayData data, float depth)
{
    return data.projectionDepth.y / (depth + data.projectionDepth.x);
}

ivec2 rayPixel(ScreenRayData data, ivec2 texel)
{
    return min(texel * data.rayStep + data.rayOffset, data.size - 1);
}

ivec2 workPixel(ScreenRayData data, ivec2 texel)
{
    return min(texel * data.workStep, data.size - 1);
}

ivec2 workSize(ScreenRayData data)
{
    return (data.size + data.workStep - 1) / data.workStep;
}

ivec2 levelSize(ScreenRayData data, uint level)
{
    return (data.size + (1 << level) - 1) >> level;
}

struct SolidDepth
{
    vec2 projection;
    float thickness;
    float spread;
};

SolidDepth makeSolidDepth(ScreenRayData data)
{
    return SolidDepth(data.projectionDepth, data.thickness, data.projectionDepth.y * (1.0 + data.thicknessShare));
}

float backDepth(SolidDepth solid, float front)
{
    float inverse = front + solid.projection.x;
    return solid.projection.y * inverse / (solid.spread + solid.thickness * inverse) - solid.projection.x;
}

vec2 loadSolid(ScreenRayData data, SolidDepth solid, uint level, ivec2 texel)
{
    uint index = level > 0u ? data.levels[level - 1u] : data.depthTexture;
    vec2 depths = texelFetch(sampler2D(textures[nonuniformEXT(index)], samplers[k_samplerNearestClamp]), texel, 0).rg;

    return vec2(depths.x, level > 0u ? depths.y : backDepth(solid, depths.x));
}

vec3 toCamera(ScreenRayData data, vec3 world)
{
    return vec3(dot(world, data.cameraRight), dot(world, data.cameraUp), dot(world, data.cameraForward));
}

vec3 toWorld(ScreenRayData data, vec3 camera)
{
    return data.cameraRight * camera.x + data.cameraUp * camera.y + data.cameraForward * camera.z;
}

vec3 cameraPosition(ScreenRayData data, vec2 pixel, float depth)
{
    vec2 ndc = (pixel - data.jitter) / vec2(data.size) * 2.0 - 1.0;
    float range = distanceFromDepth(data, depth);

    return vec3(ndc * range / data.projectionScale, range);
}

vec3 loadNormal(ScreenRayData data, ivec2 pixel)
{
    return toCamera(data, octahedralDecode(loadPixel(data.normalTexture, pixel).rg * 0.5 + 0.5));
}

vec2 chooseNoise(uvec2 pixel, uint frame)
{
    uvec2 v = pixel * 1664525u + 1013904223u;
    v.x += v.y * 1664525u;
    v.y += v.x * 1664525u;
    v ^= v >> 16u;
    v.x += v.y * 1664525u;
    v.y += v.x * 1664525u;
    v ^= v >> 16u;
    v += frame * uvec2(3242174889u, 2447445414u);

    return vec2(v >> 8u) / 16777216.0;
}

vec2 spiralOffset(uint index, uint count, float turn)
{
    float angle = float(index) * k_goldenAngle + turn;
    return vec2(cos(angle), sin(angle)) * sqrt((float(index) + 0.5) / float(count));
}

ScreenHit followLine(ScreenRayData data, vec3 start, vec3 line)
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
    SolidDepth solidDepth = makeSolidDepth(data);
    float travelled = 0.5;
    uint level = 0u;

    for(int stepIndex = 0; stepIndex < k_maxRaySteps && travelled < end; ++stepIndex)
    {
        ivec2 cell = clamp(ivec2(start.xy + safeLine * travelled + nudge), ivec2(0), last) >> level;
        vec2 toBoundary = (vec2((cell + ahead) << level) - start.xy) * perPixel;
        float leave = min(min(toBoundary.x, toBoundary.y), end);
        vec2 solid = loadSolid(data, solidDepth, level, cell);
        float enterDepth = start.z + line.z * travelled;
        float leaveDepth = start.z + line.z * leave;

        if(max(enterDepth, leaveDepth) < solid.x || min(enterDepth, leaveDepth) > solid.y)
        {
            travelled = max(leave, travelled);
            level = min(level + 1u, k_rayLevels);
            continue;
        }

        if(enterDepth < solid.x)
            travelled = clamp((solid.x - start.z) / line.z, travelled, leave);
        else if(enterDepth > solid.y)
            travelled = clamp((solid.y - start.z) / line.z, travelled, leave);

        if(level == 0u)
            return ScreenHit(true, cell, start + vec3(safeLine, line.z) * travelled);

        --level;
    }

    vec3 finish = start + vec3(safeLine, line.z) * end;
    ivec2 finishPixel = clamp(ivec2(finish.xy), ivec2(0), last);

    return ScreenHit(endsFar && travelled >= end && loadPixel(data.depthTexture, finishPixel).r >= 1.0, finishPixel, finish);
}

ScreenHit followRay(ScreenRayData data, ivec2 pixel, float depth, vec3 position, vec3 ray)
{
    vec3 line = vec3(data.projectionScale * (ray.xy * position.z - position.xy * ray.z) * 0.5 * vec2(data.size), -data.projectionDepth.y * ray.z);
    float longest = max(abs(line.x), abs(line.y));

    if(longest < k_shortestLine)
        return ScreenHit(false, pixel, vec3(0.0));

    return followLine(data, vec3(vec2(pixel) + 0.5, depth), line / longest);
}

#endif
