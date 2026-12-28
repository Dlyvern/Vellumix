#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "ambient_occlusion.glsl"
#include "static_mesh.glsl"

layout(location = 0) out vec4 outColor;

const uint k_debugBaseColor = 1u;
const uint k_debugNormal = 2u;
const uint k_debugRoughness = 3u;
const uint k_debugMetallic = 4u;
const uint k_debugOcclusion = 5u;
const uint k_debugCascades = 6u;
const uint k_debugLightCount = 7u;
const uint k_debugEmissive = 8u;
const uint k_debugContactShadows = 13u;

const float k_maxHeatLights = 16.0;
const float k_debugEmissiveWhite = 1000.0;

vec3 cascadeColor(uint cascade)
{
    const vec3 colors[5] = vec3[5](
        vec3(1.0, 0.3, 0.3),
        vec3(0.3, 1.0, 0.3),
        vec3(0.3, 0.5, 1.0),
        vec3(1.0, 1.0, 0.3),
        vec3(1.0));

    return colors[min(cascade, 4u)];
}

vec3 lightCountColor(uint count)
{
    float heat = clamp(float(count) / k_maxHeatLights, 0.0, 1.0);

    if(count == 0u)
        return vec3(0.05);

    return clamp(vec3(heat * 2.0 - 0.5, 1.5 - abs(heat * 4.0 - 2.0), 1.0 - heat * 2.5), 0.0, 1.0);
}

void applyScreenOcclusion(inout Surface surface)
{
    if(pc.scene.occlusionTexture == k_noTexture)
        return;

    vec4 screenOcclusion = texelFetch(sampler2D(textures[pc.scene.occlusionTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0);
    surface.occlusion = min(surface.occlusion, screenOcclusion.a);
    surface.openDirection = normalize(surface.normal + decodeTilt(screenOcclusion.rgb));
}

SoftSurface makeSoftSurface(Surface surface, Shading shading)
{
    SoftSurface soft;
    soft.position = surface.position;
    soft.view = shading.v;
    soft.normal = surface.normal;
    soft.geometricNormal = surface.geometricNormal;
    soft.openDirection = surface.openDirection;
    soft.diffuse = surface.albedo * (1.0 - surface.metallic);
    soft.f0 = shading.f0;
    soft.roughness = shading.roughness;
    soft.openness = surface.occlusion;
    soft.shinesThrough = surface.shinesThrough;
    soft.subsurface = surface.subsurface;

    return soft;
}

vec3 shadeLit(MeshSurface mesh)
{
    Surface surface = mesh.surface;
    Shading shading = makeShading(surface, pc.scene.cameraPosition);
    float shadow = sunShadowOn(surface);
    vec3 light = evaluateDirectLight(shading, surface, pc.scene, shadow, gl_FragCoord.xy) + evaluateSoftLight(makeSoftSurface(surface, shading), pc.scene).total;
    vec3 lit = (light + mesh.emissive) * pc.scene.exposure;

    if(pc.scene.debugView == k_debugCascades)
        lit = mix(lit, cascadeColor(selectCascade(pc.scene, inWorldPosition)) * max(shadow, 0.25), 0.6);

    if(pc.scene.debugView == k_debugLightCount)
    {
        uint count = pc.scene.lightCount > 0u ? findCluster(pc.scene, gl_FragCoord.xy, inWorldPosition).count : 0u;
        lit = lightCountColor(count) * (0.4 + 0.6 * max(dot(shading.n, shading.v), 0.0));
    }

    return min(lit, vec3(k_maxColor));
}

vec3 shadeMesh()
{
    MeshSurface mesh = loadMeshSurface();
    applyScreenOcclusion(mesh.surface);

    switch(pc.scene.debugView)
    {
        case k_debugBaseColor: return mesh.surface.albedo;
        case k_debugNormal: return mesh.surface.normal * 0.5 + 0.5;
        case k_debugRoughness: return vec3(mesh.surface.roughness);
        case k_debugMetallic: return vec3(mesh.surface.metallic);
        case k_debugOcclusion: return vec3(mesh.surface.occlusion);
        case k_debugEmissive: return min(mesh.emissive / k_debugEmissiveWhite, vec3(1.0));
        case k_debugContactShadows: return vec3(contactShadow());
    }

    return shadeLit(mesh);
}

void main()
{
    outColor = vec4(shadeMesh(), 1.0);
}
