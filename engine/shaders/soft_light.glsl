#ifndef VLX_SOFT_LIGHT_GLSL
#define VLX_SOFT_LIGHT_GLSL

#include "ambient_occlusion.glsl"
#include "lighting.glsl"
#include "screen_rays.glsl"

layout(constant_id = 1) const bool k_subsurface = false;

layout(push_constant) uniform PushConstants
{
    ScreenRayData rays;
    SceneData scene;
    uint smoothNormalTexture;
    uint subsurfaceTexture;
} pc;

const float k_maxColor = 65000.0;

struct SoftPixel
{
    vec3 color;
    vec3 reflection;
    vec3 radiance;
};

vec3 loadWorldNormal(uint index, ivec2 pixel)
{
    return octahedralDecode(loadPixel(index, pixel).rg * 0.5 + 0.5);
}

SoftSurface loadSoftSurface(ScreenRayData data, SceneData scene, ivec2 pixel, float depth)
{
    vec3 fromCamera = toWorld(data, cameraPosition(data, vec2(pixel) + 0.5, depth));
    vec4 mirror = loadPixel(data.mirrorTexture, pixel);
    vec4 diffuse = loadPixel(data.diffuseTexture, pixel);

    SoftSurface surface;
    surface.position = scene.cameraPosition + fromCamera;
    surface.view = normalize(-fromCamera);
    surface.normal = loadWorldNormal(data.normalTexture, pixel);
    surface.geometricNormal = loadWorldNormal(pc.smoothNormalTexture, pixel);
    surface.openDirection = surface.normal;
    surface.diffuse = diffuse.rgb * diffuse.rgb;
    surface.f0 = mirror.rgb * mirror.rgb;
    surface.roughness = max(mirror.a, k_leastRoughness);
    surface.openness = diffuse.a;
    surface.shinesThrough = false;
    surface.subsurface = vec3(0.0);

    if(scene.occlusionTexture != k_noTexture)
    {
        vec4 screenOcclusion = loadPixel(scene.occlusionTexture, pixel);
        surface.openness = min(surface.openness, screenOcclusion.a);
        surface.openDirection = normalize(surface.normal + decodeTilt(screenOcclusion.rgb));
    }

    if(k_subsurface)
    {
        vec3 subsurface = loadPixel(pc.subsurfaceTexture, pixel).rgb;
        surface.subsurface = subsurface * subsurface;
        surface.shinesThrough = subsurface != vec3(0.0);
    }

    return surface;
}

SoftPixel shadeSoftLight()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = loadPixel(pc.rays.depthTexture, pixel).r;

    if(depth >= 1.0)
        discard;

    SoftLight light = evaluateSoftLight(loadSoftSurface(pc.rays, pc.scene, pixel, depth), pc.scene);

    SoftPixel result;
    result.color = min(light.total * pc.scene.exposure, vec3(k_maxColor));
    result.reflection = min(light.reflection * pc.scene.exposure, vec3(k_maxColor));
    result.radiance = min(light.radiance * pc.scene.exposure, vec3(k_maxColor));
    return result;
}

#endif
