#ifndef VLX_PREVIEW_STUDIO_GLSL
#define VLX_PREVIEW_STUDIO_GLSL

#include "constants.glsl"

const float k_ballRadius = 0.5;
const vec3 k_floorAlbedo = vec3(0.22);

const float k_wallRadiance = 70.0;
const float k_ceilingRadiance = 150.0;
const float k_softIlluminance = 600.0;

struct StudioPanel
{
    vec3 direction;
    vec2 halfSize;
    float radiance;
};

const uint k_panelCount = 3u;
const StudioPanel k_panels[k_panelCount] = StudioPanel[k_panelCount](
    StudioPanel(vec3(-0.75, 0.55, 0.45), vec2(0.42, 0.5), 480.0),
    StudioPanel(vec3(0.95, 0.35, 0.2), vec2(0.12, 0.6), 650.0),
    StudioPanel(vec3(0.15, 0.65, -0.8), vec2(0.6, 0.14), 700.0));

float panelShare(StudioPanel panel, vec3 direction)
{
    const float k_softness = 0.06;

    vec3 center = normalize(panel.direction);
    float facing = dot(direction, center);

    if(facing <= 0.0)
        return 0.0;

    vec3 side = normalize(cross(vec3(0.0, 1.0, 0.0), center));
    vec2 place = abs(vec2(dot(direction, side), dot(direction, cross(center, side)))) / facing;
    vec2 inside = 1.0 - smoothstep(panel.halfSize - k_softness, panel.halfSize + k_softness, place);

    return inside.x * inside.y;
}

float lampGlow(vec3 direction, vec3 lightDirection, float sunIlluminance)
{
    const float k_glowPower = 96.0;
    const float k_glowShare = 0.1;

    return sunIlluminance * k_glowShare * (k_glowPower + 1.0) / (2.0 * k_pi) * pow(max(dot(direction, lightDirection), 0.0), k_glowPower);
}

vec3 studioRadiance(vec3 direction, vec3 lightDirection, float sunIlluminance)
{
    if(direction.y < 0.0)
    {
        float reach = k_ballRadius * length(direction.xz) / -direction.y;
        vec3 floorRadiance = k_floorAlbedo / k_pi * (sunIlluminance * lightDirection.y + k_softIlluminance);

        return mix(floorRadiance, vec3(k_wallRadiance), smoothstep(1.0, 5.0, reach));
    }

    float radiance = mix(k_wallRadiance, k_ceilingRadiance, smoothstep(0.0, 1.0, direction.y));

    for(uint i = 0u; i < k_panelCount; ++i)
        radiance += k_panels[i].radiance * panelShare(k_panels[i], direction);

    return vec3(radiance + lampGlow(direction, lightDirection, sunIlluminance));
}

#endif
