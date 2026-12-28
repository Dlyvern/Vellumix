#ifndef VLX_AMBIENT_OCCLUSION_GLSL
#define VLX_AMBIENT_OCCLUSION_GLSL

#include "bindless.glsl"

const uint k_occlusionLevels = 5u;
const float k_occlusionFalloff = 0.6;
const float k_rawOpennessRange = 1.5;
const float k_tiltRange = 3.0;
const float k_tiltCentre = 128.0 / 255.0;
const float k_unusableStep = 1e9;

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer OcclusionData
{
    vec3 cameraRight;
    float radius;
    vec3 cameraUp;
    float strength;
    vec3 cameraForward;
    float farthest;
    vec2 projectionScale;
    vec2 projectionDepth;
    ivec2 size;
    uint sliceCount;
    uint stepCount;
    uint depthTexture;
    uint rawTexture;
    uint levels[k_occlusionLevels];
};

struct PixelToView
{
    vec2 scale;
    vec2 offset;
};

vec3 encodeTilt(vec3 tilt)
{
    return tilt / k_tiltRange + k_tiltCentre;
}

vec3 decodeTilt(vec3 encoded)
{
    return (encoded - k_tiltCentre) * k_tiltRange;
}

float loadDepth(OcclusionData data, uint level, ivec2 texel)
{
    return texelFetch(sampler2D(textures[nonuniformEXT(data.levels[level])], samplers[k_samplerNearestClamp]), texel, 0).r;
}

PixelToView pixelToView(OcclusionData data)
{
    vec2 edge = 1.0 / data.projectionScale;
    return PixelToView(2.0 * edge / vec2(data.size), -edge);
}

vec3 viewPosition(PixelToView toView, vec2 pixel, float depth)
{
    return vec3((pixel * toView.scale + toView.offset) * depth, depth);
}

vec3 surfaceStep(OcclusionData data, PixelToView toView, ivec2 pixel, vec3 position, ivec2 axis)
{
    ivec2 last = data.size - 1;
    float before = loadDepth(data, 0u, max(pixel - axis, ivec2(0)));
    float beforeNext = loadDepth(data, 0u, max(pixel - axis * 2, ivec2(0)));
    float after = loadDepth(data, 0u, min(pixel + axis, last));
    float afterNext = loadDepth(data, 0u, min(pixel + axis * 2, last));

    float errorBefore = abs(2.0 / before - 1.0 / beforeNext - 1.0 / position.z);
    float errorAfter = abs(2.0 / after - 1.0 / afterNext - 1.0 / position.z);

    if(any(lessThan(pixel - axis * 2, ivec2(0))))
        errorBefore = k_unusableStep;

    if(any(greaterThan(pixel + axis * 2, last)))
        errorAfter = k_unusableStep;

    if(errorBefore < errorAfter)
        return position - viewPosition(toView, vec2(pixel - axis) + 0.5, before);

    return viewPosition(toView, vec2(pixel + axis) + 0.5, after) - position;
}

vec3 viewNormal(OcclusionData data, PixelToView toView, ivec2 pixel, vec3 position)
{
    vec3 across = surfaceStep(data, toView, pixel, position, ivec2(1, 0));
    vec3 along = surfaceStep(data, toView, pixel, position, ivec2(0, 1));
    vec3 normal = normalize(cross(across, along));

    return dot(normal, position) > 0.0 ? -normal : normal;
}

#endif
