#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "ambient_occlusion.glsl"
#include "decals.glsl"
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
const uint k_debugTextureDetail = 14u;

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

const float k_mostAnisotropy = 16.0;

float findMissingDetail(uint tiledTexture, vec2 uv)
{
    if(tiledTexture == k_noTexture)
        return 0.0;

    vec2 size = vec2(textureSize(sampler2D(textures[nonuniformEXT(tiledTexture & k_textureMask)], samplers[k_samplerNearestClamp]), 0));
    vec2 sideways = dFdx(uv) * size;
    vec2 upwards = dFdy(uv) * size;

    float both = dot(sideways, sideways) + dot(upwards, upwards);
    float area = abs(sideways.x * upwards.y - sideways.y * upwards.x);
    float longSide = sqrt(0.5 * (both + sqrt(max(both * both - 4.0 * area * area, 0.0))));
    float shortSide = max(area / max(longSide, 1e-8), longSide / k_mostAnisotropy);

    float level = log2(max(shortSide, 1e-8)) + pc.scene.textureBias;
    return clamp(-level, 0.0, float(getMissingLevels(tiledTexture)));
}

vec3 textureDetailColor(Surface surface)
{
    MaterialData material = pc.materials.items[inMaterialIndex];
    vec2 uv = inUv * material.repeat;

    float missing = findMissingDetail(material.baseColorTexture, uv);
    missing = max(missing, findMissingDetail(material.normalTexture, uv));
    missing = max(missing, findMissingDetail(material.ormTexture, uv));
    missing = max(missing, findMissingDetail(material.emissiveTexture, uv));

    vec3 color = missing > 0.0 ? mix(vec3(0.9, 0.7, 0.1), vec3(0.9, 0.05, 0.05), clamp(missing * 0.5, 0.0, 1.0)) : vec3(0.1, 0.6, 0.15);
    return color * (0.4 + 0.6 * abs(dot(surface.normal, normalize(pc.scene.cameraPosition - inWorldPosition))));
}

void applyScreenOcclusion(inout Surface surface)
{
    if(pc.scene.occlusionTexture == k_noTexture)
        return;

    vec4 screenOcclusion = texelFetch(sampler2D(textures[pc.scene.occlusionTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0);
    surface.occlusion = min(surface.occlusion, screenOcclusion.a);
    surface.openDirection = normalize(surface.normal + decodeTilt(screenOcclusion.rgb));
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
    applyDecals(mesh);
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
        case k_debugTextureDetail: return textureDetailColor(mesh.surface);
    }

    return shadeLit(mesh);
}

void main()
{
    outColor = vec4(shadeMesh(), 1.0);
}
