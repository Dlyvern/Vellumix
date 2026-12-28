#ifndef VLX_REFLECTION_DATA_GLSL
#define VLX_REFLECTION_DATA_GLSL

#include "screen_rays.glsl"

const float k_minRoughness = 0.045;
const float k_softRoughness = 0.6;

struct MirrorSurface
{
    bool reflects;
    float depth;
    float roughness;
    float softness;
    float alpha;
    vec3 position;
    vec3 normal;
    vec3 view;
};

MirrorSurface loadSurface(ScreenRayData data, ivec2 pixel)
{
    MirrorSurface surface;
    surface.depth = loadPixel(data.depthTexture, pixel).r;
    surface.roughness = loadPixel(data.mirrorTexture, pixel).a;
    surface.reflects = surface.depth < 1.0 && surface.roughness <= data.maxRoughness;
    surface.softness = min(surface.roughness / k_softRoughness, 1.0);
    surface.alpha = max(surface.roughness, k_minRoughness) * max(surface.roughness, k_minRoughness);
    surface.position = cameraPosition(data, vec2(pixel) + 0.5, surface.depth);
    surface.normal = loadNormal(data, pixel);
    surface.view = normalize(-surface.position);

    return surface;
}

#endif
