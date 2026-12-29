#ifndef VLX_PROBE_DATA_GLSL
#define VLX_PROBE_DATA_GLSL

const float k_probeIrradianceSize = 8.0;
const float k_probeDistanceSize = 16.0;
const float k_probeReflectionSize = 16.0;
const float k_probeOffsetRange = 0.5;
const uint k_probeMaxGrids = 2u;

struct ProbeGrid
{
    ivec3 firstCell;
    float spacing;
    ivec3 count;
    uint firstProbe;
    ivec3 firstSlot;
    uint padding;
};

struct ProbePlace
{
    vec3 offset;
    float fade;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ProbePlaces
{
    uvec2 items[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ProbeData
{
    ProbeGrid grids[k_probeMaxGrids];
    uint irradianceTexture;
    uint skyVisibilityTexture;
    uint distanceTexture;
    uint reflectionTexture;
    vec2 irradianceTexel;
    vec2 distanceTexel;
    vec2 reflectionTexel;
    uint reflectionSkyTexture;
    uint gridCount;
    float leakProtection;
    uint columnBits;
    ProbePlaces places;
};

ProbePlace loadProbePlace(ProbeData probes, uint probe)
{
    uvec2 bits = probes.places.items[probe];
    vec3 offset = vec3(unpackSnorm2x16(bits.x), unpackSnorm2x16(bits.y).x);

    return ProbePlace(offset * k_probeOffsetRange, unpackUnorm2x16(bits.y).y);
}

#endif
