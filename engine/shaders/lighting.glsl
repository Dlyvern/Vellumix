#ifndef VLX_LIGHTING_GLSL
#define VLX_LIGHTING_GLSL

#include "brdf.glsl"
#include "constants.glsl"
#include "ibl.glsl"
#include "lights.glsl"
#include "occlusion_bounces.glsl"
#include "probes.glsl"
#include "scene_data.glsl"
#include "shadows.glsl"

const float k_subsurfaceGlowShare = 0.3;
const float k_subsurfaceGlowPower = 4.0;
const vec3 k_neighbourColor = vec3(0.4);

struct Surface
{
    vec3 albedo;
    bool shinesThrough;
    vec3 subsurface;
    vec3 normal;
    vec3 geometricNormal;
    vec3 position;
    float roughness;
    float metallic;
    float occlusion;
    vec3 openDirection;
};

vec3 fresnelSchlick(vec3 f0, float VdotH)
{
    float f = pow(1.0 - VdotH, 5.0);
    return f0 + (1.0 - f0) * f;
}

struct Shading
{
    vec3 n;
    vec3 v;
    vec3 f0;
    vec3 mirrorGain;
    vec3 diffuseColor;
    bool shinesThrough;
    vec3 subsurfaceColor;
    float NdotV;
    float roughness;
    float alpha;
};

vec3 evaluateLight(Shading shading, vec3 l, vec3 illuminance)
{
    vec3 h = normalize(shading.v + l);

    float NdotL = max(dot(shading.n, l), 0.0);
    float NdotH = max(dot(shading.n, h), 0.0);
    float VdotH = max(dot(shading.v, h), 0.0);

    vec3 f = fresnelSchlick(shading.f0, VdotH);
    vec3 specular = distributionGgx(NdotH, shading.alpha) * visibilitySmithGgxCorrelated(shading.NdotV, NdotL, shading.alpha) * f * shading.mirrorGain;
    vec3 diffuse = (1.0 - f) * shading.diffuseColor;

    return (diffuse + specular) * illuminance * NdotL;
}

vec3 evaluateLightThrough(Shading shading, vec3 l, vec3 illuminance)
{
    float fromBehind = max(-dot(shading.n, l), 0.0);
    float againstLight = max(-dot(shading.v, l), 0.0);
    float glow = mix(1.0, (k_subsurfaceGlowPower + 2.0) * 0.5 * pow(againstLight, k_subsurfaceGlowPower), k_subsurfaceGlowShare);

    return shading.subsurfaceColor * illuminance * (fromBehind * glow);
}

vec3 evaluateLocalLights(Shading shading, SceneData scene, vec3 position, vec3 geometricNormal, vec2 fragCoord)
{
    if(scene.lightCount == 0u)
        return vec3(0.0);

    LightCluster cluster = findCluster(scene, fragCoord, position);
    vec3 result = vec3(0.0);

    for(uint i = 0u; i < cluster.count; ++i)
    {
        Light light = scene.lights.items[scene.lightIndices.items[cluster.firstIndex + i]];
        vec3 toLight = light.position - position;

        if(dot(toLight, toLight) >= light.range * light.range)
            continue;

        vec3 l = toLight / max(length(toLight), 1e-4);
        vec3 illuminance = lightIlluminance(light, toLight, l);

        bool fromBehind = dot(shading.n, l) <= 0.0;

        if((fromBehind && !shading.shinesThrough) || illuminance == vec3(0.0))
            continue;

        vec3 arriving = shading.shinesThrough && fromBehind ? evaluateLightThrough(shading, l, illuminance) : evaluateLight(shading, l, illuminance);
        vec3 shadowNormal = shading.shinesThrough && dot(geometricNormal, l) < 0.0 ? -geometricNormal : geometricNormal;
        result += arriving * localShadow(scene, light, leaveSurface(scene, position, shadowNormal, l), shadowNormal);
    }

    return result;
}

float cloudShadow(SceneData scene, vec3 position)
{
    if(scene.cloudShadowTexture == k_noTexture)
        return 1.0;

    vec2 uv = (position.xz - scene.cloudShadowOrigin) * scene.cloudShadowScale + 0.5;
    return textureLod(sampler2D(textures[scene.cloudShadowTexture], samplers[k_samplerLinearClamp]), uv, 0.0).r;
}

float coneOverlap(float cosA, float cosB, float cosBetween)
{
    float a = acos(cosA);
    float b = acos(cosB);
    float between = acos(clamp(cosBetween, -1.0, 1.0));
    float inside = abs(a - b);
    float edge = 1.0 - clamp((between - inside) / max(a + b - inside, 1e-4), 0.0, 1.0);

    return smoothstep(0.0, 1.0, edge) * (1.0 - max(cosA, cosB));
}

float reflectionOpenness(float openness, vec3 openDirection, vec3 n, vec3 reflection, float alpha)
{
    float lobe = max(alpha, 0.01);
    float cosLobe = exp2(-3.32193 * lobe * lobe);
    float open = coneOverlap(0.0, cosLobe, dot(n, reflection));
    float visible = coneOverlap(sqrt(1.0 - openness), cosLobe, dot(openDirection, reflection));

    return visible >= open ? 1.0 : visible / open;
}

vec3 softIlluminance(SceneData scene, vec3 position, vec3 geometricNormal, vec3 view, vec3 normal)
{
    vec3 irradiance = vec3(0.0);

    if(scene.iblTexture != k_noTexture)
        irradiance = sampleSkyIrradiance(scene.iblTexture, normal) * scene.skyScale;

    ProbeData probes = scene.probes;

    if(probes.irradianceTexture != k_noTexture)
    {
        ProbeLight light = sampleProbes(probes, position, geometricNormal, view, normal, normal, false);
        irradiance = irradiance * (1.0 - light.share) + light.irradiance;
    }

    return scene.ambientIlluminance + irradiance;
}

void setMirrorColor(inout Shading shading, vec3 f0)
{
    shading.f0 = f0;
    shading.mirrorGain = bounceGain(f0, firstBounceShare(shading.alpha, shading.NdotV));
}

Shading makeShading(Surface surface, vec3 cameraPosition)
{
    Shading shading;
    shading.n = surface.normal;
    shading.v = normalize(cameraPosition - surface.position);
    shading.diffuseColor = (1.0 - surface.metallic) * surface.albedo / k_pi;
    shading.shinesThrough = surface.shinesThrough;
    shading.subsurfaceColor = shading.diffuseColor * surface.subsurface;
    shading.NdotV = clamp(dot(shading.n, shading.v), k_leastNdotV, 1.0);
    shading.roughness = max(surface.roughness, k_leastRoughness);
    shading.alpha = shading.roughness * shading.roughness;
    setMirrorColor(shading, mix(vec3(0.04), surface.albedo, surface.metallic));

    return shading;
}

vec3 evaluateDirectLight(Shading shading, Surface surface, SceneData scene, float sunShadow, vec2 fragCoord)
{
    vec3 sun = evaluateLight(shading, scene.sunDirection, scene.sunIlluminance);

    if(shading.shinesThrough)
        sun += evaluateLightThrough(shading, scene.sunDirection, scene.sunIlluminance);

    return sun * sunShadow * cloudShadow(scene, surface.position) + evaluateLocalLights(shading, scene, surface.position, surface.geometricNormal, fragCoord);
}

struct SoftSurface
{
    vec3 position;
    vec3 view;
    vec3 normal;
    vec3 geometricNormal;
    vec3 openDirection;
    vec3 diffuse;
    vec3 f0;
    float roughness;
    float openness;
    bool shinesThrough;
    vec3 subsurface;
};

struct SoftLight
{
    vec3 total;
    vec3 reflection;
    vec3 radiance;
};

vec3 neighbourRadiance(SceneData scene, vec3 irradiance, ProbeLight probeLight, float openness)
{
    vec3 radiance = irradiance / k_pi * k_neighbourColor;

    if(scene.probes.reflectionTexture != k_noTexture)
        radiance = min(radiance, mix(radiance, scene.ambientIlluminance / k_pi * k_neighbourColor, probeLight.share) + probeLight.roughReflection);

    return radiance * occlusionWithBounces(openness, k_neighbourColor);
}

SoftLight evaluateSoftLight(SoftSurface surface, SceneData scene)
{
    vec3 reflection = reflect(-surface.view, surface.normal);
    vec3 irradiance = vec3(0.0);
    vec3 reflected = vec3(0.0);

    if(scene.iblTexture != k_noTexture)
    {
        irradiance = sampleSkyIrradiance(scene.iblTexture, surface.openDirection) * scene.skyScale;
        reflected = sampleSkyRadiance(scene.iblTexture, reflection, surface.roughness) * scene.skyScale;
    }

    ProbeData probes = scene.probes;
    ProbeLight probeLight = ProbeLight(vec3(0.0), 0.0, vec3(0.0), 0.0, vec3(0.0), 0.0);

    if(probes.irradianceTexture != k_noTexture)
    {
        probeLight = sampleProbes(probes, surface.position, surface.geometricNormal, surface.view, surface.openDirection, reflection, true);
        float skyShare = 1.0 - probeLight.share;

        irradiance = irradiance * skyShare + probeLight.irradiance;
        reflected = reflected * skyShare + probeReflection(probes, probeLight, reflected, surface.roughness);
    }

    irradiance += scene.ambientIlluminance;
    reflected += scene.ambientIlluminance / k_pi;

    vec3 arriving = irradiance;

    if(surface.shinesThrough)
        arriving += surface.subsurface * softIlluminance(scene, surface.position, -surface.geometricNormal, -surface.view, -surface.normal);

    float reflectionShare = reflectionOpenness(surface.openness, surface.openDirection, surface.normal, reflection, surface.roughness * surface.roughness);

    vec3 neighbour = neighbourRadiance(scene, irradiance, probeLight, surface.openness);
    vec3 mirrored = max(reflected * occlusionWithBounces(reflectionShare, surface.f0), mix(neighbour, reflected, reflectionShare));

    SoftLight light;
    light.reflection = findMirrorShare(surface.f0, surface.roughness, surface.normal, surface.view) * mirrored;
    light.total = surface.diffuse / k_pi * arriving * occlusionWithBounces(surface.openness, surface.diffuse) + light.reflection;
    light.radiance = irradiance / k_pi;
    return light;
}

#endif
