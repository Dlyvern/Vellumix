#ifndef VLX_LIGHTING_GLSL
#define VLX_LIGHTING_GLSL

#include "constants.glsl"
#include "ibl.glsl"
#include "lights.glsl"
#include "scene_data.glsl"

struct Surface
{
    vec3 albedo;
    vec3 normal;
    vec3 position;
    float roughness;
    float metallic;
    float occlusion;
};

float distributionGgx(float NdotH, float alpha)
{
    float alpha2 = alpha * alpha;
    float d = NdotH * NdotH * (alpha2 - 1.0) + 1.0;
    return alpha2 / (k_pi * d * d);
}

float visibilitySmithGgxCorrelated(float NdotV, float NdotL, float alpha)
{
    float alpha2 = alpha * alpha;
    float ggxV = NdotL * sqrt(NdotV * NdotV * (1.0 - alpha2) + alpha2);
    float ggxL = NdotV * sqrt(NdotL * NdotL * (1.0 - alpha2) + alpha2);
    return 0.5 / max(ggxV + ggxL, 1e-5);
}

vec3 fresnelSchlick(vec3 f0, float VdotH)
{
    float f = pow(1.0 - VdotH, 5.0);
    return f0 + (1.0 - f0) * f;
}

vec3 envBrdfApprox(vec3 f0, float roughness, float NdotV)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

struct Shading
{
    vec3 n;
    vec3 v;
    vec3 f0;
    vec3 diffuseColor;
    float NdotV;
    float alpha;
};

vec3 evaluateLight(Shading shading, vec3 l, vec3 illuminance)
{
    vec3 h = normalize(shading.v + l);

    float NdotL = max(dot(shading.n, l), 0.0);
    float NdotH = max(dot(shading.n, h), 0.0);
    float VdotH = max(dot(shading.v, h), 0.0);

    vec3 f = fresnelSchlick(shading.f0, VdotH);
    vec3 specular = distributionGgx(NdotH, shading.alpha) * visibilitySmithGgxCorrelated(shading.NdotV, NdotL, shading.alpha) * f;
    vec3 diffuse = (1.0 - f) * shading.diffuseColor;

    return (diffuse + specular) * illuminance * NdotL;
}

vec3 evaluateLocalLights(Shading shading, SceneData scene, vec3 position, vec2 fragCoord)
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
        result += evaluateLight(shading, l, lightIlluminance(light, toLight, l));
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

vec3 evaluateLighting(Surface surface, SceneData scene, float sunShadow, vec2 fragCoord)
{
    float roughness = max(surface.roughness, 0.045);

    Shading shading;
    shading.n = surface.normal;
    shading.v = normalize(scene.cameraPosition - surface.position);
    shading.f0 = mix(vec3(0.04), surface.albedo, surface.metallic);
    shading.diffuseColor = (1.0 - surface.metallic) * surface.albedo / k_pi;
    shading.NdotV = max(dot(shading.n, shading.v), 1e-4);
    shading.alpha = roughness * roughness;

    vec3 sun = evaluateLight(shading, scene.sunDirection, scene.sunIlluminance) * (sunShadow * cloudShadow(scene, surface.position));
    vec3 localLights = evaluateLocalLights(shading, scene, surface.position, fragCoord);

    vec3 ambientDiffuse = shading.diffuseColor * scene.ambientIlluminance;
    vec3 environmentBrdf = envBrdfApprox(shading.f0, roughness, shading.NdotV);
    vec3 ambientSpecular = environmentBrdf * scene.ambientIlluminance / k_pi;

    if(scene.iblTexture != k_noTexture)
    {
        vec3 reflection = reflect(-shading.v, shading.n);

        ambientDiffuse += shading.diffuseColor * sampleSkyIrradiance(scene.iblTexture, shading.n) * scene.skyScale;
        ambientSpecular += environmentBrdf * sampleSkyRadiance(scene.iblTexture, reflection, roughness) * scene.skyScale;
    }
    vec3 ambient = (ambientDiffuse + ambientSpecular) * surface.occlusion;

    return sun + localLights + ambient;
}

#endif
