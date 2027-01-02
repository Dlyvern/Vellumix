#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "constants.glsl"
#include "soft_sun_data.glsl"

layout(location = 0) out float outLit;

const float k_searchSlack = 1.5;
const float k_filterSlack = 0.5;
const float k_narrowestRadius = 1.5;
const float k_ownSurfaceTexels = 2.0;
const float k_facesAway = -0.2;
const float k_flatShare = 0.1;
const float k_depthRounding = 2e-7;

struct Blockers
{
    vec4 distances;
    vec4 weights;
};

struct SunMap
{
    vec2 corner;
    vec2 place;
    float depth;
    float resolution;
    float range;
    float nearest;
    float texelSize;
    float radiusPerMetre;
    float widest;
    float ownSurface;
};

SunMap openSunMap(uint cascade, vec3 position)
{
    vec3 projected = (pc.shadows.cascadeMatrices[cascade] * vec4(position, 1.0)).xyz;

    SunMap map;
    map.resolution = 0.5 / pc.shadows.sunTexelSize;
    map.corner = vec2(cascade & 1u, cascade >> 1u) * map.resolution;
    map.place = (projected.xy * 0.5 + 0.5) * map.resolution;
    map.depth = projected.z;
    map.range = pc.shadows.cascadeRanges[cascade];
    map.nearest = pc.shadows.cascadeNearBlockers[cascade] * map.range;
    map.texelSize = pc.shadows.cascadeTexelSizes[cascade];
    map.radiusPerMetre = pc.shadows.sunTangent / map.texelSize;
    map.widest = pc.shadows.cascadeWidestRadii[cascade];
    map.ownSurface = k_ownSurfaceTexels * map.texelSize + pc.shadows.surfaceError * distance(position, pc.cameraPosition) / k_leastFacing;

    return map;
}

Blockers loadBlockers(SunMap map, vec2 offset)
{
    vec2 place = map.place + offset - 0.5;
    vec2 first = clamp(floor(place), vec2(0.0), vec2(map.resolution - 2.0));
    vec2 part = clamp(place - first, 0.0, 1.0);
    vec4 depths = textureGather(sampler2D(textures[pc.shadows.sunTexture], samplers[k_samplerNearestClamp]), (map.corner + first + 1.0) * pc.shadows.sunTexelSize);

    Blockers blockers;
    blockers.distances = (map.depth - depths) * map.range;
    blockers.weights = vec4((1.0 - part.x) * part.y, part.x * part.y, part.x * (1.0 - part.y), (1.0 - part.x) * (1.0 - part.y));

    return blockers;
}

float findRadius(SunMap map, vec2 turns, out bool isCovered, out bool isOpen)
{
    float radiusSum = 0.0;
    float count = 0.0;
    isCovered = false;
    isOpen = false;

    for(uint i = 0u; i < pc.searchCount; ++i)
    {
        float share = i == 0u ? 0.0 : (float(i) + turns.y) / float(pc.searchCount);
        float away = map.widest * share * share;
        float angle = float(i) * k_goldenAngle + turns.x * 2.0 * k_pi;
        vec4 distances = loadBlockers(map, vec2(cos(angle), sin(angle)) * away).distances;
        vec4 radii = distances * map.radiusPerMetre;
        vec4 isFar = step(map.nearest, distances) * step(away - k_searchSlack, radii);

        radiusSum += dot(radii, isFar);
        count += dot(isFar, vec4(1.0));
        isOpen = isOpen || any(lessThan(distances, vec4(map.ownSurface + away * map.texelSize)));
        isCovered = isCovered || (i == 0u && !isOpen);
    }

    return count > 0.0 ? clamp(radiusSum / count, k_narrowestRadius, max(map.widest, k_narrowestRadius)) : 0.0;
}

float findLit(uint cascade, vec3 position, vec2 turns)
{
    SunMap map = openSunMap(cascade, position);

    if(map.depth >= 1.0)
        return k_noFarBlockers;

    bool isCovered;
    bool isOpen;
    float radius = findRadius(map, turns, isCovered, isOpen);

    if(radius <= 0.0)
        return isCovered ? k_unknown : k_noFarBlockers;

    if(!isOpen)
        return 0.0;

    float open = 0.0;
    float blocked = 0.0;

    for(uint i = 0u; i < pc.filterCount; ++i)
    {
        vec2 offset = spiralOffset(i, pc.filterCount, turns.x * 2.0 * k_pi) * radius;
        float away = length(offset);
        Blockers blockers = loadBlockers(map, offset);
        vec4 isFar = step(max(map.nearest, away * k_filterSlack / map.radiusPerMetre), blockers.distances);
        vec4 isOwn = 1.0 - step(map.ownSurface + away * map.texelSize, blockers.distances);

        blocked += dot(isFar, blockers.weights);
        open += dot(isOwn * (1.0 - isFar), blockers.weights);
    }

    return open + blocked > 0.0 ? open / (open + blocked) : k_unknown;
}

float blendLit(float next, float lit, float share)
{
    if(lit >= k_unknown)
        return next;

    if(next >= k_unknown)
        return lit;

    return min(next, lit) > 1.0 ? k_noFarBlockers : mix(min(next, 1.0), min(lit, 1.0), share);
}

bool isFlat(ScreenRayData data, ivec2 pixel, float depth)
{
    for(int reach = 1; reach <= 2; ++reach)
    {
        for(int i = 0; i < 2; ++i)
        {
            ivec2 axis = ivec2(1 - i, i) * reach;
            float before = loadDepth(data, pixel - axis);
            float after = loadDepth(data, pixel + axis);

            if(abs(before + after - 2.0 * depth) > k_flatShare * abs(after - before) + k_depthRounding)
                return false;
        }
    }

    return true;
}

void main()
{
    ScreenRayData data = pc.data;
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = loadDepth(data, pixel);
    outLit = k_noFarBlockers;

    if(depth >= 1.0)
        return;

    vec3 position = cameraPosition(data, gl_FragCoord.xy, depth);
    uint cascade = 0u;

    while(cascade < k_cascadeCount && position.z >= pc.shadows.cascadeSplits[cascade])
        ++cascade;

    if(cascade >= k_cascadeCount)
        return;

    if(isFlat(data, pixel, depth) && dot(surfaceNormal(data, pixel, position, depth), toCamera(data, data.sunDirection)) < k_facesAway)
    {
        outLit = k_unknown;
        return;
    }

    float number = patternNumber(pixel);
    vec2 turns = (vec2(number, mod(number * 7.0, 16.0)) + 0.5) / 16.0;
    vec3 worldPosition = pc.cameraPosition + toWorld(data, position);
    float splitFar = pc.shadows.cascadeSplits[cascade];
    float splitNear = cascade == 0u ? 0.0 : pc.shadows.cascadeSplits[cascade - 1u];
    float blend = clamp((splitFar - position.z) / ((splitFar - splitNear) * k_cascadeBlend), 0.0, 1.0);

    outLit = findLit(cascade, worldPosition, turns);

    if(blend < 1.0)
        outLit = blendLit(cascade + 1u < k_cascadeCount ? findLit(cascade + 1u, worldPosition, turns) : k_noFarBlockers, outLit, blend);
}
