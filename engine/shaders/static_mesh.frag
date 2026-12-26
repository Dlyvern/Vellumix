#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

#include "ambient_occlusion.glsl"
#include "bindless.glsl"
#include "cutout.glsl"
#include "lighting.glsl"
#include "material_data.glsl"
#include "shadows.glsl"

layout(constant_id = 0) const bool k_alphaMask = false;

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inWorldPosition;
layout(location = 3) flat in uint inMaterialIndex;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    layout(offset = 72) Materials materials;
    layout(offset = 80) SceneData scene;
} pc;

const uint k_debugBaseColor = 1u;
const uint k_debugNormal = 2u;
const uint k_debugRoughness = 3u;
const uint k_debugMetallic = 4u;
const uint k_debugOcclusion = 5u;
const uint k_debugCascades = 6u;
const uint k_debugLightCount = 7u;
const uint k_debugEmissive = 8u;

const float k_maxHeatLights = 16.0;
const float k_maxColor = 65000.0;
const float k_debugEmissiveWhite = 1000.0;

vec4 sampleMaterialTexture(uint index, vec2 uv)
{
    return texture(sampler2D(textures[nonuniformEXT(index)], samplers[k_samplerLinearRepeat]), uv, pc.scene.textureBias);
}

vec3 applyNormalMap(vec3 n, vec3 sampled)
{
    vec3 dpdx = dFdx(inWorldPosition);
    vec3 dpdy = dFdy(inWorldPosition);
    vec2 duvdx = dFdx(inUv);
    vec2 duvdy = dFdy(inUv);

    vec3 dpdyPerp = cross(dpdy, n);
    vec3 dpdxPerp = cross(n, dpdx);
    vec3 t = dpdyPerp * duvdx.x + dpdxPerp * duvdy.x;
    vec3 b = dpdyPerp * duvdx.y + dpdxPerp * duvdy.y;

    float lengthSquared = max(dot(t, t), dot(b, b));

    if(lengthSquared <= 0.0)
        return n;

    float scale = inversesqrt(lengthSquared);
    return normalize(mat3(t * scale, b * scale, n) * sampled);
}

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

void main()
{
    MaterialData material = pc.materials.items[inMaterialIndex];

    if(k_alphaMask && isCutOut(material, inUv))
        discard;

    vec3 baseColor = material.baseColorFactor.rgb;

    if(material.baseColorTexture != k_noTexture)
        baseColor *= sampleMaterialTexture(material.baseColorTexture, inUv).rgb;

    vec3 geometricNormal = normalize(inNormal);

    if(k_alphaMask && !gl_FrontFacing)
        geometricNormal = -geometricNormal;

    vec3 n = geometricNormal;

    if(material.normalTexture != k_noTexture)
    {
        vec2 xy = sampleMaterialTexture(material.normalTexture, inUv).rg * 2.0 - 1.0;
        vec3 sampled = vec3(xy, sqrt(max(1.0 - dot(xy, xy), 0.0)));
        n = applyNormalMap(n, sampled);
    }

    float occlusion = 1.0;
    float roughness = material.roughness;
    float metallic = material.metallic;

    if(material.ormTexture != k_noTexture)
    {
        vec3 orm = sampleMaterialTexture(material.ormTexture, inUv).rgb;
        occlusion = mix(1.0, orm.r, material.occlusionStrength);
        roughness *= orm.g;
        metallic *= orm.b;
    }

    Surface surface;
    surface.albedo = baseColor;
    surface.normal = n;
    surface.geometricNormal = geometricNormal;
    surface.position = inWorldPosition;
    surface.roughness = clamp(roughness, 0.0, 1.0);
    surface.metallic = clamp(metallic, 0.0, 1.0);
    surface.occlusion = occlusion;
    surface.openDirection = n;

    if(pc.scene.occlusionTexture != k_noTexture)
    {
        vec4 screenOcclusion = texelFetch(sampler2D(textures[pc.scene.occlusionTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0);
        surface.occlusion = min(occlusion, screenOcclusion.a);
        surface.openDirection = normalize(n + decodeTilt(screenOcclusion.rgb));
    }

    vec3 emissive = material.emissive;

    if(material.emissiveTexture != k_noTexture)
        emissive *= sampleMaterialTexture(material.emissiveTexture, inUv).rgb;

    uint debugView = pc.scene.debugView;

    if(debugView == k_debugBaseColor)
        outColor = vec4(surface.albedo, 1.0);
    else if(debugView == k_debugNormal)
        outColor = vec4(n * 0.5 + 0.5, 1.0);
    else if(debugView == k_debugRoughness)
        outColor = vec4(vec3(surface.roughness), 1.0);
    else if(debugView == k_debugMetallic)
        outColor = vec4(vec3(surface.metallic), 1.0);
    else if(debugView == k_debugOcclusion)
        outColor = vec4(vec3(surface.occlusion), 1.0);
    else if(debugView == k_debugEmissive)
        outColor = vec4(min(emissive / k_debugEmissiveWhite, vec3(1.0)), 1.0);
    else
    {
        float shadow = sunShadow(pc.scene, inWorldPosition, geometricNormal);
        vec3 lit = (evaluateLighting(surface, pc.scene, shadow, gl_FragCoord.xy) + emissive) * pc.scene.exposure;

        if(debugView == k_debugCascades)
            lit = mix(lit, cascadeColor(selectCascade(pc.scene, inWorldPosition)) * max(shadow, 0.25), 0.6);

        if(debugView == k_debugLightCount)
        {
            uint count = pc.scene.lightCount > 0u ? findCluster(pc.scene, gl_FragCoord.xy, inWorldPosition).count : 0u;
            lit = lightCountColor(count) * (0.4 + 0.6 * max(dot(n, normalize(pc.scene.cameraPosition - inWorldPosition)), 0.0));
        }

        outColor = vec4(min(lit, vec3(k_maxColor)), 1.0);
    }
}
