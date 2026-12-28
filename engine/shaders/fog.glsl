#ifndef VLX_FOG_GLSL
#define VLX_FOG_GLSL

#include "lighting.glsl"

struct FogCells
{
    ivec3 count;
    uint picture;
    ivec2 tileCount;
    uint oldPicture;
    uint averagePicture;
};

layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer FogData
{
    mat4 worldFromScreen;
    vec3 color;
    float density;
    float height;
    float fade;
    float sunGlow;
    uint depthTexture;
    SceneData scene;
    float reach;
    uint frame;
    mat4 previousScreenFromWorld;
    FogCells sunCells;
    FogCells softCells;
    FogCells lampCells;
    uint probeTexture;
    mat4 screenFromWorld;
};

const uint k_fogProbeColumns = 256u;
const float k_flatRise = 0.01;
const float k_thickestFog = 60.0;

float fogShareAt(FogData fog, float altitude)
{
    return exp(-max(altitude - fog.height, 0.0) / fog.fade);
}

float fogBelow(FogData fog, float altitude)
{
    float above = altitude - fog.height;
    return above <= 0.0 ? above : fog.fade * (1.0 - exp(-above / fog.fade));
}

float fogTransmittance(FogData fog, float altitude, float rise, float range)
{
    float climb = rise * range;
    float share = abs(climb) < k_flatRise * fog.fade ? fogShareAt(fog, altitude + climb * 0.5) : (fogBelow(fog, altitude + climb) - fogBelow(fog, altitude)) / climb;

    return exp(-min(fog.density * share * range, k_thickestFog));
}

float fogPhase(FogData fog, float cosTheta)
{
    float g = fog.sunGlow;
    float g2 = g * g;

    return (1.0 - g2) / (4.0 * k_pi * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5));
}

vec3 fogSunLight(FogData fog, vec3 direction)
{
    return fog.scene.sunIlluminance * fogPhase(fog, dot(direction, fog.scene.sunDirection));
}

vec3 fogSkyLight(FogData fog)
{
    SceneData scene = fog.scene;

    if(scene.iblTexture == k_noTexture)
        return vec3(0.0);

    vec3 fromAbove = sampleSkyIrradiance(scene.iblTexture, vec3(0.0, 1.0, 0.0));
    vec3 fromBelow = sampleSkyIrradiance(scene.iblTexture, vec3(0.0, -1.0, 0.0));

    return (fromAbove + fromBelow) * 0.5 * scene.skyScale / k_pi;
}

#endif
