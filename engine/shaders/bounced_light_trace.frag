#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "bounced_light.glsl"
#include "constants.glsl"
#include "ibl.glsl"
#include "probes.glsl"
#include "scene_data.glsl"

layout(location = 0) out vec4 outHit;
layout(location = 1) out float outLength;

layout(push_constant) uniform PushConstants
{
    ScreenRayData rays;
    SceneData scene;
} pc;

const float k_backFacing = 0.2;
const float k_brightestHit = 64.0;
const float k_highestShare = 8.0;
const float k_skyRoughness = 0.3;
const float k_darkestLight = 1e-6;
const vec3 k_brightness = vec3(0.2126, 0.7152, 0.0722);

vec3 chooseRay(vec3 normal, vec2 noise)
{
    float angle = 2.0 * k_pi * noise.x;
    float height = 1.0 - 2.0 * noise.y;
    float radius = sqrt(max(1.0 - height * height, 0.0));
    vec3 ray = normal * 1.001 + vec3(radius * cos(angle), radius * sin(angle), height);

    return normalize(ray);
}

vec3 softRadiance(SceneData scene, vec3 position, vec3 normal, vec3 view, vec3 ray)
{
    vec3 sky = scene.iblTexture != k_noTexture ? sampleSkyRadiance(scene.iblTexture, ray, k_skyRoughness) * scene.skyScale : vec3(0.0);
    vec3 result = sky + scene.ambientIlluminance / k_pi;
    ProbeData probes = scene.probes;

    if(probes.irradianceTexture == k_noTexture)
        return result;

    ProbeLight light = sampleProbes(probes, position, normal, view, ray, ray, true);
    vec3 known = probes.reflectionTexture != k_noTexture ? light.sharpReflection + sky * light.skyVisibility : light.irradiance / k_pi;

    return result - sky * light.share + known;
}

void main()
{
    ScreenRayData data = pc.rays;
    ivec2 pixel = rayPixel(data, ivec2(gl_FragCoord.xy));
    LitPoint point = loadPoint(data, pixel);

    outHit = vec4(0.0);
    outLength = k_nothingKnown;

    if(!receivesLight(data, pixel, point.depth))
        return;

    outLength = 0.0;

    vec3 ray = chooseRay(point.normal, chooseNoise(uvec2(pixel), data.frame));
    ScreenHit hit = followRay(data, pixel, point.depth, point.position, ray);

    if(!hit.found || loadPixel(data.depthTexture, hit.pixel).r >= 1.0 || dot(loadNormal(data, hit.pixel), ray) > k_backFacing)
        return;

    vec3 position = pc.scene.cameraPosition + toWorld(data, point.position);
    vec3 soft = softRadiance(pc.scene, position, toWorld(data, point.normal), toWorld(data, normalize(-point.position)), toWorld(data, ray)) * pc.scene.exposure;
    float around = dot(loadPixel(data.softLightTexture, pixel).rgb, k_brightness);

    vec3 found = min(loadPixel(data.colorTexture, hit.pixel).rgb, vec3(k_brightestHit));
    float replaced = around > k_darkestLight ? dot(min(soft, vec3(k_brightestHit)), k_brightness) / around : 0.0;

    outHit = vec4(found, min(replaced, k_highestShare));
    outLength = max(distance(cameraPosition(data, hit.point.xy, hit.point.z), point.position), 0.001);
}
