#ifndef VLX_FOG_RAY_GLSL
#define VLX_FOG_RAY_GLSL

#include "fog_cells.glsl"

const int k_fogRaySteps = 4;

vec4 fogAlongRay(FogData fog, vec3 start, vec3 direction, float range, float look)
{
    float opacity = 1.0 - fogTransmittance(fog, start.y, direction.y, range);

    if(opacity <= 0.0)
        return vec4(0.0);

    SceneData scene = fog.scene;
    vec3 openAir = fogSkyLight(fog) + scene.ambientIlluminance / k_pi;
    vec3 sunLight = fogSunLight(fog, direction) * cloudShadow(scene, start);
    vec3 light = vec3(0.0);
    float before = 1.0;

    for(int i = 0; i < k_fogRaySteps; ++i)
    {
        float stepEnd = range * float(i + 1) / float(k_fogRaySteps);
        float after = fogTransmittance(fog, start.y, direction.y, stepEnd);
        vec3 position = start + direction * (stepEnd - look * range / float(k_fogRaySteps));
        vec4 screen = fog.screenFromWorld * vec4(position, 1.0);
        vec2 uv = screen.xy / screen.w * 0.5 + 0.5;
        bool known = screen.w > 0.0 && screen.w < fog.reach;

        vec3 found = known && fog.softCells.picture != k_noTexture ? readCells(fog.softCells, fog.softCells.picture, uv, depthToSlice(fog, fog.softCells, screen.w) - 0.5).rgb : openAir;
        found += known && fog.sunCells.picture != k_noTexture ? sunLight * readCells(fog.sunCells, fog.sunCells.picture, uv, depthToSlice(fog, fog.sunCells, screen.w) - 0.5).r : sunLight;

        if(known && fog.lampCells.picture != k_noTexture)
            found += readCells(fog.lampCells, fog.lampCells.picture, uv, depthToSlice(fog, fog.lampCells, screen.w) - 0.5).rgb;

        light += found * (before - after);
        before = after;
    }

    return vec4(fog.color * light * scene.exposure, opacity);
}

#endif
