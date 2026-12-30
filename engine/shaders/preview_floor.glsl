#ifndef VLX_PREVIEW_FLOOR_GLSL
#define VLX_PREVIEW_FLOOR_GLSL

#include "ibl.glsl"
#include "preview_shadow.glsl"
#include "preview_studio.glsl"
#include "scene_data.glsl"

const vec3 k_background = vec3(0.024);
const float k_fadeStart = 0.5;
const float k_fadeEnd = 4.0;
const float k_tileSize = 0.25;
const float k_darkTile = 0.1;
const float k_lightTile = 0.34;

float floorShare(vec3 position)
{
    return 1.0 - smoothstep(k_fadeStart, k_fadeEnd, length(position.xz));
}

vec3 tiledAlbedo(vec3 position, vec2 width)
{
    vec2 size = max(width / k_tileSize, vec2(1e-3));
    vec2 start = (position.xz / k_tileSize + 0.5 - 0.5 * size) * 0.5;
    vec2 light = 2.0 * (abs(fract(start) - 0.5) - abs(fract(start + 0.5 * size) - 0.5)) / size;

    return vec3(mix(k_darkTile, k_lightTile, 0.5 - 0.5 * light.x * light.y));
}

vec3 floorIlluminance(SceneData scene, float lampShare, float softShare)
{
    vec3 lamp = scene.sunIlluminance * scene.sunDirection.y;
    vec3 soft = sampleSkyIrradiance(scene.iblTexture, vec3(0.0, 1.0, 0.0)) * scene.skyScale;

    return lamp * lampShare + soft * softShare;
}

vec3 floorIlluminanceAt(SceneData scene, vec3 position)
{
    float covered = pow(k_ballRadius / length(vec3(position.x, k_ballRadius, position.z)), 3.0);
    return floorIlluminance(scene, previewShadow(scene, position), 1.0 - covered);
}

vec3 lookIntoStudio(vec3 start, vec3 direction, float blur, vec3 floorRadiance, float exposure)
{
    const float k_flattestRay = 0.02;

    if(direction.y >= 0.0)
    {
        float radiance = 0.0;

        for(uint i = 0u; i < k_panelCount; ++i)
            radiance += k_panels[i].radiance * panelShare(k_panels[i], direction);

        return k_background + radiance * exposure;
    }

    float way = max(start.y, 0.0) / -direction.y;
    vec3 position = start + direction * way;
    float share = floorShare(position);

    if(share <= 0.0)
        return k_background;

    vec2 ahead = abs(direction.xz) / max(-direction.y, k_flattestRay);
    vec2 width = blur * way * (1.0 + ahead);

    return mix(k_background, tiledAlbedo(position, width) / k_pi * floorRadiance * exposure, share);
}

#endif
