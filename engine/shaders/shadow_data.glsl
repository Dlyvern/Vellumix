#ifndef VLX_SHADOW_DATA_GLSL
#define VLX_SHADOW_DATA_GLSL

const uint k_cascadeCount = 4u;
const float k_cascadeBlend = 0.1;
const float k_leastFacing = 0.25;

struct ShadowTile
{
    mat4 matrix;
    vec2 atlasOffset;
    float texelPerMetre;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ShadowTiles
{
    ShadowTile items[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer ShadowData
{
    uint sunTexture;
    float sunTexelSize;
    float normalBias;
    float filterRadius;
    vec4 cascadeSplits;
    vec4 cascadeTexelSizes;
    mat4 cascadeMatrices[k_cascadeCount];
    uint localTexture;
    float localTexelSize;
    vec2 localTileScale;
    ShadowTiles localTiles;
    uint wideSunTexture;
    float wideSunTexelSize;
    mat4 wideSunMatrix;
    vec4 cascadeRanges;
    vec4 cascadeNearBlockers;
    vec4 cascadeWidestRadii;
    float sunTangent;
    uint fogSunTexture;
    float fogSunRadius;
    float surfaceError;
    mat4 fogSunMatrix;
};

#endif
