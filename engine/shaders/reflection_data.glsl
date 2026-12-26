#ifndef VLX_REFLECTION_DATA_GLSL
#define VLX_REFLECTION_DATA_GLSL

#include "bindless.glsl"
#include "octahedral.glsl"

const uint k_reflectionLevels = 6u;
const float k_minRoughness = 0.045;
const float k_softRoughness = 0.6;
const float k_nothingKnown = -1.0;
const float k_goldenAngle = 2.39996323;

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ReflectionData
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
    uint mirrorTexture;
    uint motionTexture;
    uint hitTexture;
    uint rayTexture;
    uint reflectedTexture;
    uint lengthTexture;
    uint oldHistoryTexture;
    uint oldSurfaceTexture;
    uint newHistoryTexture;
    uint newSurfaceTexture;
    uint levels[k_reflectionLevels];
};

struct MirrorSurface
{
    bool reflects;
    float depth;
    float roughness;
    float softness;
    float alpha;
    vec3 position;
    vec3 normal;
    vec3 view;
};

vec4 loadPixel(uint index, ivec2 pixel)
{
    return texelFetch(sampler2D(textures[index], samplers[k_samplerNearestClamp]), pixel, 0);
}

float distanceFromDepth(ReflectionData data, float depth)
{
    return data.projectionDepth.y / (depth + data.projectionDepth.x);
}

float depthFromDistance(ReflectionData data, float range)
{
    return data.projectionDepth.y / range - data.projectionDepth.x;
}

ivec2 rayPixel(ReflectionData data, ivec2 texel)
{
    return min(texel * data.rayStep + data.rayOffset, data.size - 1);
}

ivec2 workPixel(ReflectionData data, ivec2 texel)
{
    return min(texel * data.workStep, data.size - 1);
}

ivec2 workSize(ReflectionData data)
{
    return (data.size + data.workStep - 1) / data.workStep;
}

ivec2 levelSize(ReflectionData data, uint level)
{
    return (data.size + (1 << level) - 1) >> level;
}

vec2 loadSolid(ReflectionData data, uint level, ivec2 texel)
{
    if(level > 0u)
        return texelFetch(sampler2D(textures[nonuniformEXT(data.levels[level - 1u])], samplers[k_samplerNearestClamp]), texel, 0).rg;

    float front = loadPixel(data.depthTexture, texel).r;
    float range = distanceFromDepth(data, front);

    return vec2(front, depthFromDistance(data, range * (1.0 + data.thicknessShare) + data.thickness));
}

vec3 toCamera(ReflectionData data, vec3 world)
{
    return vec3(dot(world, data.cameraRight), dot(world, data.cameraUp), dot(world, data.cameraForward));
}

vec3 toWorld(ReflectionData data, vec3 camera)
{
    return data.cameraRight * camera.x + data.cameraUp * camera.y + data.cameraForward * camera.z;
}

vec3 cameraPosition(ReflectionData data, vec2 pixel, float depth)
{
    vec2 ndc = (pixel - data.jitter) / vec2(data.size) * 2.0 - 1.0;
    float range = distanceFromDepth(data, depth);

    return vec3(ndc * range / data.projectionScale, range);
}

vec3 loadNormal(ReflectionData data, ivec2 pixel)
{
    return toCamera(data, octahedralDecode(loadPixel(data.normalTexture, pixel).rg * 0.5 + 0.5));
}

MirrorSurface loadSurface(ReflectionData data, ivec2 pixel)
{
    MirrorSurface surface;
    surface.depth = loadPixel(data.depthTexture, pixel).r;
    surface.roughness = loadPixel(data.mirrorTexture, pixel).a;
    surface.reflects = surface.depth < 1.0 && surface.roughness <= data.maxRoughness;
    surface.softness = min(surface.roughness / k_softRoughness, 1.0);
    surface.alpha = max(surface.roughness, k_minRoughness) * max(surface.roughness, k_minRoughness);
    surface.position = cameraPosition(data, vec2(pixel) + 0.5, surface.depth);
    surface.normal = loadNormal(data, pixel);
    surface.view = normalize(-surface.position);

    return surface;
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

#endif
