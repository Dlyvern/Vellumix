#ifndef VLX_STATIC_MESH_GLSL
#define VLX_STATIC_MESH_GLSL

#include "bindless.glsl"
#include "cutout.glsl"
#include "lighting.glsl"
#include "material_data.glsl"
#include "octahedral.glsl"
#include "shadows.glsl"

layout(constant_id = 0) const bool k_alphaMask = false;
layout(constant_id = 1) const bool k_subsurface = false;

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inWorldPosition;
layout(location = 3) flat in uint inMaterialIndex;

layout(push_constant) uniform PushConstants
{
    layout(offset = 72) Materials materials;
    layout(offset = 80) SceneData scene;
} pc;

const float k_maxColor = 65000.0;

struct MeshSurface
{
    Surface surface;
    vec3 emissive;
};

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

float contactShadow()
{
    if(pc.scene.contactShadowTexture == k_noTexture)
        return 1.0;

    return texelFetch(sampler2D(textures[pc.scene.contactShadowTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).r;
}

float sunShadowHere(vec3 normal)
{
    float farLit = 2.0;

    if(pc.scene.softSunTexture != k_noTexture)
        farLit = texelFetch(sampler2D(textures[pc.scene.softSunTexture], samplers[k_samplerNearestClamp]), ivec2(gl_FragCoord.xy), 0).r;

    if(farLit <= 0.0)
        return 0.0;

    bool hasFarBlockers = farLit <= 1.0;
    float lit = sunShadow(pc.scene, inWorldPosition, normal, hasFarBlockers);

    return hasFarBlockers ? lit * farLit : lit;
}

float sunShadowOn(Surface surface)
{
    bool sunShinesThrough = surface.shinesThrough && dot(surface.geometricNormal, pc.scene.sunDirection) < 0.0;
    return min(sunShadowHere(sunShinesThrough ? -surface.geometricNormal : surface.geometricNormal), contactShadow());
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

MeshSurface loadMeshSurface()
{
    MaterialData material = pc.materials.items[inMaterialIndex];

    if(k_alphaMask && isCutOut(material, inUv))
        discard;

    vec3 baseColor = material.baseColorFactor.rgb;

    if(material.baseColorTexture != k_noTexture)
        baseColor *= sampleMaterialTexture(material.baseColorTexture, inUv).rgb;

    vec3 geometricNormal = normalize(inNormal);

    if(!gl_FrontFacing)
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
    surface.shinesThrough = k_subsurface;
    surface.subsurface = material.subsurfaceColor * material.subsurface;
    surface.normal = n;
    surface.geometricNormal = geometricNormal;
    surface.position = inWorldPosition;
    surface.roughness = clamp(roughness, 0.0, 1.0);
    surface.metallic = clamp(metallic, 0.0, 1.0);
    surface.occlusion = occlusion;
    surface.openDirection = n;

    vec3 emissive = material.emissive;

    if(material.emissiveTexture != k_noTexture)
        emissive *= sampleMaterialTexture(material.emissiveTexture, inUv).rgb;

    return MeshSurface(surface, emissive);
}

#endif
