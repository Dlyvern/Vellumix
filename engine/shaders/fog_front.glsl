#ifndef VLX_FOG_FRONT_GLSL
#define VLX_FOG_FRONT_GLSL

#include "fog_cells.glsl"

const int k_cloudSamples = 4;

float cloudShadowAlong(FogData fog, vec3 direction, float range)
{
    SceneData scene = fog.scene;
    float reach = min(range, 3.0 / fog.density);
    float lit = 0.0;

    for(int i = 0; i < k_cloudSamples; ++i)
        lit += cloudShadow(scene, scene.cameraPosition + direction * (reach * (float(i) + 0.5) / float(k_cloudSamples)));

    return lit / float(k_cloudSamples);
}

vec4 fogInFront(FogData fog, vec2 uv, vec3 direction, float range)
{
    vec3 camera = fog.scene.cameraPosition;
    float opacity = 1.0 - fogTransmittance(fog, camera.y, direction.y, range);

    if(opacity <= 0.0)
        return vec4(0.0);

    float depthPerMetre = dot(direction, fog.scene.cameraForward);
    float near = min(range, fog.reach / depthPerMetre);
    float nearShare = (1.0 - fogTransmittance(fog, camera.y, direction.y, near)) / opacity;
    float sun = cloudShadowAlong(fog, direction, range);
    vec3 soft = fogSkyLight(fog) + fog.scene.ambientIlluminance / k_pi;

    if(fog.sunCells.averagePicture != k_noTexture)
        sun *= mix(1.0, readAverage(fog, fog.sunCells, uv, near * depthPerMetre).r, nearShare);

    if(fog.softCells.averagePicture != k_noTexture)
        soft = mix(soft, readAverage(fog, fog.softCells, uv, near * depthPerMetre).rgb, nearShare);

    vec3 light = soft + fogSunLight(fog, direction) * sun;

    if(fog.lampCells.averagePicture != k_noTexture)
        light += readSmoothAverage(fog, fog.lampCells, uv, near * depthPerMetre).rgb * nearShare;

    return vec4(fog.color * light * (opacity * fog.scene.exposure), opacity);
}

#endif
