#ifndef VLX_PROBE_DATA_GLSL
#define VLX_PROBE_DATA_GLSL

const float k_probeIrradianceSize = 8.0;
const float k_probeDistanceSize = 16.0;
const float k_probeReflectionSize = 16.0;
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

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ProbeFades
{
    float items[];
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
    ProbeFades fades;
};

#endif
