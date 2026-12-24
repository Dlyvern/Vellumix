#ifndef VLX_SCENE_DATA_GLSL
#define VLX_SCENE_DATA_GLSL

struct Light
{
    vec3 position;
    float range;
    vec3 intensity;
    float coneScale;
    vec3 direction;
    float coneOffset;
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
    uint shadowTexture;
    vec3 cameraPosition;
    float normalBias;
    vec3 cameraForward;
    float filterRadius;
    vec4 cascadeSplits;
    vec4 cascadeTexelSizes;
    mat4 shadowMatrices[4];
    float shadowTexelSize;
    uint lightCount;
    float clusterSliceScale;
    float clusterSliceBias;
    vec2 clusterTileScale;
    Lights lights;
    LightClusters lightClusters;
    LightIndices lightIndices;
    vec3 skyScale;
    uint iblTexture;
    vec2 cloudShadowOrigin;
    float cloudShadowScale;
    uint cloudShadowTexture;
};

#endif
