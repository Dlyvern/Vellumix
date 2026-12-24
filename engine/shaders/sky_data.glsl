#ifndef VLX_SKY_DATA_GLSL
#define VLX_SKY_DATA_GLSL

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer SkyData
{
    mat4 inverseViewProjection;
    mat4 previousViewProjection;
    vec3 cameraPosition;
    float cameraAltitude;
    vec3 sunDirection;
    float sunAngularRadius;
    vec3 luminanceScale;
    float haze;
    vec3 groundColor;
    float sunDiskScale;
    vec2 cloudOffset;
    vec2 cirrusOffset;
    vec2 cloudExtent;
    float cloudBottom;
    float cloudTop;
    float cloudCoverage;
    float cloudDensity;
    float cirrusAmount;
    float time;
    float historyWeight;
    float aerialPerspective;
    uint frameIndex;
    uint cloudSteps;
    uint transmittanceTexture;
    uint multiScatteringTexture;
    uint skyViewTexture;
    uint ambientTexture;
    uint noiseTexture;
    uint cloudTexture;
    uint cloudHistoryTexture;
    uint depthTexture;
};

#endif
