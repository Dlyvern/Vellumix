#ifndef VLX_FOG_CELLS_GLSL
#define VLX_FOG_CELLS_GLSL

#include "fog.glsl"

const float k_sliceGrowth = 3.0;
const vec3 k_lookStep = vec3(0.8191725134, 0.6710436067, 0.5497004779);
const float k_wallCells = 8.0;
const float k_inFrontOfWall = 0.98;
const float k_hiddenWeight = 0.1;

struct FogLook
{
    vec2 uv;
    float near;
    float far;
    vec3 ray;
    float share;
    vec3 position;
    float weight;
};

struct OldFogCell
{
    vec2 uv;
    float slice;
    bool known;
};

float sliceToDepth(FogData fog, FogCells cells, float slice)
{
    return fog.reach * (exp(k_sliceGrowth * slice / float(cells.count.z)) - 1.0) / (exp(k_sliceGrowth) - 1.0);
}

float depthToSlice(FogData fog, FogCells cells, float viewDepth)
{
    return float(cells.count.z) * log(1.0 + viewDepth / fog.reach * (exp(k_sliceGrowth) - 1.0)) / k_sliceGrowth;
}

vec3 viewRay(FogData fog, vec2 uv)
{
    vec4 world = fog.worldFromScreen * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 direction = world.xyz / world.w - fog.scene.cameraPosition;

    return direction / dot(direction, fog.scene.cameraForward);
}

float surfaceDepth(FogData fog, vec2 uv)
{
    ivec2 size = textureSize(sampler2D(textures[fog.depthTexture], samplers[k_samplerNearestClamp]), 0);
    float depth = texelFetch(sampler2D(textures[fog.depthTexture], samplers[k_samplerNearestClamp]), min(ivec2(uv * vec2(size)), size - 1), 0).r;
    vec4 world = fog.worldFromScreen * vec4(uv * 2.0 - 1.0, depth, 1.0);

    return 1.0 / max(world.w, 1e-6);
}

ivec2 cellTexel(FogCells cells, ivec3 cell)
{
    return ivec2(cell.z % cells.tileCount.x, cell.z / cells.tileCount.x) * cells.count.xy + cell.xy;
}

vec4 readSlice(FogCells cells, uint picture, vec2 uv, int slice)
{
    vec2 size = vec2(cells.count.xy);
    vec2 position = vec2(cellTexel(cells, ivec3(0, 0, slice))) + clamp(uv * size, vec2(0.5), size - 0.5);

    return textureLod(sampler2D(textures[picture], samplers[k_samplerLinearClamp]), position / (size * vec2(cells.tileCount)), 0.0);
}

vec4 readCells(FogCells cells, uint picture, vec2 uv, float slice)
{
    float position = clamp(slice, 0.0, float(cells.count.z - 1));
    int lower = int(position);
    int upper = min(lower + 1, cells.count.z - 1);

    return mix(readSlice(cells, picture, uv, lower), readSlice(cells, picture, uv, upper), position - float(lower));
}

vec4 readAverage(FogData fog, FogCells cells, vec2 uv, float viewDepth)
{
    return readCells(cells, cells.averagePicture, uv, depthToSlice(fog, cells, viewDepth) - 1.0);
}

vec4 readSmoothAverage(FogData fog, FogCells cells, vec2 uv, float viewDepth)
{
    vec2 size = vec2(cells.count.xy);
    vec2 position = uv * size - 0.5;
    vec2 base = floor(position);
    vec2 after = position - base;
    vec2 before = 1.0 - after;

    vec2 first = before * before * before / 6.0;
    vec2 last = after * after * after / 6.0;
    vec2 second = 2.0 / 3.0 - after * after * (1.0 - after * 0.5);
    vec2 lowerWeight = first + second;
    vec2 upperWeight = 1.0 - lowerWeight;
    vec2 lower = (base - 0.5 + second / lowerWeight) / size;
    vec2 upper = (base + 1.5 + last / upperWeight) / size;

    vec4 top = mix(readAverage(fog, cells, vec2(upper.x, lower.y), viewDepth), readAverage(fog, cells, lower, viewDepth), lowerWeight.x);
    vec4 bottom = mix(readAverage(fog, cells, upper, viewDepth), readAverage(fog, cells, vec2(lower.x, upper.y), viewDepth), lowerWeight.x);

    return mix(bottom, top, lowerWeight.y);
}

vec3 randomOffset(uvec3 cell)
{
    uvec3 value = cell * 1664525u + 1013904223u;
    value.x += value.y * value.z;
    value.y += value.z * value.x;
    value.z += value.x * value.y;
    value ^= value >> 16u;
    value.x += value.y * value.z;
    value.y += value.z * value.x;
    value.z += value.x * value.y;

    return vec3(value >> 16u) / 65536.0;
}

FogLook chooseLook(FogData fog, FogCells cells, ivec3 cell, uint index)
{
    vec3 place = fract(randomOffset(uvec3(cell)) + float(index) * k_lookStep);
    vec2 uv = (vec2(cell.xy) + place.xy) / vec2(cells.count.xy);
    float near = sliceToDepth(fog, cells, float(cell.z));
    float far = sliceToDepth(fog, cells, float(cell.z + 1));
    float thickness = far - near;
    float surface = surfaceDepth(fog, uv);
    float weight = surface > near ? 1.0 : k_hiddenWeight;

    if(surface > near)
        far = min(far, surface);

    float depth = mix(near, far, place.z);

    if(surface <= near && surface > near - k_wallCells * thickness)
    {
        depth = surface * k_inFrontOfWall;
        near = max(surface - thickness, 0.0);
        far = depth;
    }

    vec3 ray = viewRay(fog, uv);
    return FogLook(uv, near, far, ray, place.z, fog.scene.cameraPosition + ray * depth, weight);
}

OldFogCell findOldCell(FogData fog, FogCells cells, ivec3 cell)
{
    vec2 uv = (vec2(cell.xy) + 0.5) / vec2(cells.count.xy);
    vec3 center = fog.scene.cameraPosition + viewRay(fog, uv) * sliceToDepth(fog, cells, float(cell.z) + 0.5);
    vec4 previous = fog.previousScreenFromWorld * vec4(center, 1.0);

    OldFogCell old;
    old.uv = previous.xy / previous.w * 0.5 + 0.5;
    old.known = cells.oldPicture != k_noTexture && previous.w > 0.0 && previous.w < fog.reach && all(greaterThanEqual(old.uv, vec2(0.0))) && all(lessThanEqual(old.uv, vec2(1.0)));
    old.slice = old.known ? depthToSlice(fog, cells, previous.w) - 0.5 : 0.0;
    return old;
}

#endif
