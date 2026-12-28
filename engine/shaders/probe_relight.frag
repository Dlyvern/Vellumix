#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "lighting.glsl"
#include "probe_fill.glsl"

layout(location = 0) flat in uint inItem;
layout(location = 1) flat in ivec2 inOrigin;

layout(location = 0) out vec4 outRadiance;

const float k_skyRoughness = 0.3;
const float k_maxRadiance = 60000.0;
const float k_maxReflectance = 0.95;

vec3 skyRadiance(SceneData scene, vec3 direction)
{
    if(scene.iblTexture == k_noTexture)
        return vec3(0.0);

    return sampleSkyRadiance(scene.iblTexture, direction, k_skyRoughness) * scene.skyScale;
}

vec3 sunIlluminanceAt(SceneData scene, vec3 position, vec3 normal)
{
    float cosine = dot(normal, scene.sunDirection);

    if(cosine <= 0.0 || scene.sunIlluminance == vec3(0.0))
        return vec3(0.0);

    return scene.sunIlluminance * (cosine * wideSunShadow(scene, position, normal) * cloudShadow(scene, position));
}

vec3 lampIlluminanceAt(SceneData scene, vec3 position, vec3 normal)
{
    vec3 result = vec3(0.0);

    for(uint i = 0u; i < scene.probeLightCount; ++i)
    {
        Light light = scene.lights.items[scene.probeLights.items[i]];
        vec3 toLight = light.position - position;

        if(dot(toLight, toLight) >= light.range * light.range)
            continue;

        vec3 l = toLight / max(length(toLight), 1e-4);
        float cosine = dot(normal, l);

        if(cosine <= 0.0)
            continue;

        vec3 illuminance = lightIlluminance(light, toLight, l);

        if(illuminance != vec3(0.0))
            result += illuminance * (cosine * localShadow(scene, light, position, normal));
    }

    return result;
}

vec3 bouncedIlluminanceAt(SceneData scene, vec3 position, vec3 normal, vec3 toProbe)
{
    ProbeData probes = scene.probes;

    if(probes.irradianceTexture == k_noTexture)
        return vec3(0.0);

    ProbeLight light = sampleProbes(probes, position, normal, toProbe, normal, normal, false);
    vec3 result = light.irradiance;

    if(light.coverage < 1.0 && scene.iblTexture != k_noTexture)
        result += sampleSkyIrradiance(scene.iblTexture, normal) * scene.skyScale * (1.0 - light.coverage);

    return result;
}

vec3 illuminanceAt(SceneData scene, vec3 position, vec3 normal, vec3 toProbe)
{
    vec3 result = sunIlluminanceAt(scene, position, normal) + lampIlluminanceAt(scene, position, normal);

    if(pc.manyBounces != 0u)
        result += bouncedIlluminanceAt(scene, position, normal, toProbe);

    return result;
}

void main()
{
    SceneData scene = pc.scene;
    ivec2 local = ivec2(gl_FragCoord.xy) - inOrigin;
    ivec2 texel = probeSourceOrigin(inItem) + local;

    vec3 direction = normalize(probeTexelDirection(vec2(local) + 0.5, float(pc.detail)));
    float reach = fetchProbeSource(2u, texel).r;

    if(abs(reach) >= k_probeMiss)
    {
        outRadiance = vec4(min(skyRadiance(scene, direction), vec3(k_maxRadiance)), 1.0);
        return;
    }

    if(reach < 0.0)
    {
        outRadiance = vec4(0.0);
        return;
    }

    vec3 position = pc.tiles.items[inItem].position + direction * reach;
    vec3 normal = octahedralDecode(fetchProbeSource(1u, texel).rg);
    vec4 surface = fetchProbeSource(0u, texel);
    vec3 glow = fetchProbeSource(3u, texel).rgb;
    vec3 reflectance = surface.rgb * pc.bounceStrength;
    vec3 illuminance = illuminanceAt(scene, position, normal, -direction);
    vec3 radiance;

    if(surface.a > 0.5)
        radiance = glow * pc.glowStrength + min(reflectance, vec3(k_maxReflectance)) * illuminance / k_pi;
    else
    {
        vec3 transmittance = reflectance * glow;
        vec3 total = reflectance + transmittance;
        float limit = k_maxReflectance / max(max(total.r, max(total.g, total.b)), k_maxReflectance);

        radiance = (reflectance * illuminance + transmittance * illuminanceAt(scene, position, -normal, direction)) * limit / k_pi;
    }

    outRadiance = vec4(min(radiance, vec3(k_maxRadiance)), 0.0);
}
