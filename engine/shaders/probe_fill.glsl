#ifndef VLX_PROBE_FILL_GLSL
#define VLX_PROBE_FILL_GLSL

#include "bindless.glsl"
#include "scene_data.glsl"

const float k_probeMiss = 50000.0;
const uint k_probeFacesX = 3u;
const uint k_probeFacesY = 2u;

const vec3 k_probeFaceForward[6] = vec3[6](
    vec3(1.0, 0.0, 0.0), vec3(-1.0, 0.0, 0.0),
    vec3(0.0, 1.0, 0.0), vec3(0.0, -1.0, 0.0),
    vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, -1.0));

const vec3 k_probeFaceUp[6] = vec3[6](
    vec3(0.0, 1.0, 0.0), vec3(0.0, 1.0, 0.0),
    vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, 1.0),
    vec3(0.0, 1.0, 0.0), vec3(0.0, 1.0, 0.0));

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer ProbePictures
{
    uint words[];
};

struct ProbeTile
{
    vec3 position;
    float blend;
    uint slot;
    float maxDistance;
    ProbePictures pictures;
    uint hasGlow;
    ProbePictures light;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ProbeTiles
{
    ProbeTile items[];
};

layout(push_constant) uniform PushConstants
{
    ProbeTiles tiles;
    uvec2 targetSize;
    uvec2 tileSize;
    uint targetColumns;
    uint targetBySlot;
    uint sourceColumns;
    uint sourceBySlot;
    uint sources[4];
    uint detail;
    SceneData scene;
    float bounceStrength;
    float glowStrength;
    uint manyBounces;
} pc;

vec3 probeTexelDirection(vec2 texel, float detail)
{
    uvec2 cell = uvec2(texel / detail);
    uint face = min(cell.y * k_probeFacesX + cell.x, 5u);
    vec2 position = (texel - vec2(cell) * detail) / detail * 2.0 - 1.0;

    vec3 forward = k_probeFaceForward[face];
    vec3 right = cross(forward, k_probeFaceUp[face]);
    vec3 up = cross(right, forward);

    return forward + right * position.x - up * position.y;
}

ivec2 probeDirectionTexel(vec3 direction, uint detail)
{
    uint face = 0u;
    float depth = dot(direction, k_probeFaceForward[0]);

    for(uint i = 1u; i < 6u; ++i)
    {
        float candidate = dot(direction, k_probeFaceForward[i]);

        if(candidate > depth)
        {
            depth = candidate;
            face = i;
        }
    }

    vec3 right = cross(k_probeFaceForward[face], k_probeFaceUp[face]);
    vec3 up = cross(right, k_probeFaceForward[face]);
    vec2 position = vec2(dot(direction, right), -dot(direction, up)) / depth * 0.5 + 0.5;
    ivec2 texel = clamp(ivec2(position * float(detail)), ivec2(0), ivec2(detail) - 1);

    return ivec2(face % k_probeFacesX, face / k_probeFacesX) * int(detail) + texel;
}

float probeTexelWeight(vec3 direction)
{
    float lengthSquared = dot(direction, direction);
    return 1.0 / (lengthSquared * sqrt(lengthSquared));
}

ivec2 probeSourceOrigin(uint item)
{
    uint index = pc.sourceBySlot != 0u ? pc.tiles.items[item].slot : item;
    return ivec2(index % pc.sourceColumns, index / pc.sourceColumns) * ivec2(k_probeFacesX, k_probeFacesY) * int(pc.detail);
}

vec4 fetchProbeSource(uint source, ivec2 texel)
{
    return texelFetch(sampler2D(textures[pc.sources[source]], samplers[k_samplerNearestClamp]), texel, 0);
}

#endif
