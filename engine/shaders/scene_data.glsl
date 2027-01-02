#ifndef VLX_SCENE_DATA_GLSL
#define VLX_SCENE_DATA_GLSL

#include "ground_data.glsl"
#include "probe_data.glsl"
#include "shadow_data.glsl"

struct Light
{
    vec3 position;
    float range;
    vec3 intensity;
    float coneScale;
    vec3 direction;
    float coneOffset;
    uint shadowTile;
    uint shadowTileCount;
};

struct LightCluster
{
    uint firstIndex;
    uint count;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Lights
{
    Light items[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer LightClusters
{
    LightCluster items[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer LightIndices
{
    uint items[];
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer SceneData
{
    vec3 sunDirection;
    float exposure;
    vec3 sunIlluminance;
    uint debugView;
    vec3 ambientIlluminance;
    uint lightCount;
    vec3 cameraPosition;
    float clusterSliceScale;
    vec3 cameraForward;
    float clusterSliceBias;
    vec2 clusterTileScale;
    ShadowData shadows;
    Lights lights;
    LightClusters lightClusters;
    LightIndices lightIndices;
    vec2 cloudShadowOrigin;
    vec3 skyScale;
    uint iblTexture;
    float cloudShadowScale;
    uint cloudShadowTexture;
    ProbeData probes;
    LightIndices probeLights;
    uint probeLightCount;
    uint occlusionTexture;
    float textureBias;
    uint contactShadowTexture;
    uint softSunTexture;
    uvec2 fog;
    uvec2 sky;
    uvec2 motion;
    uvec2 rays;
    uvec2 boxValues;
    uint decalColorTexture;
    uint decalSlopeTexture;
    uint decalRoughnessTexture;
    float materialTime;
    uint decalGlowTexture;
    GroundData ground;
};

#endif
