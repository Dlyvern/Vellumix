#ifndef VLX_STATIC_MESH_GLSL
#define VLX_STATIC_MESH_GLSL

#include "bindless.glsl"
#include "cutout.glsl"
#include "lighting.glsl"
#include "material_data.glsl"
#include "octahedral.glsl"
#include "shadows.glsl"
#include "tiled_texture.glsl"

layout(constant_id = 0) const bool k_alphaMask = false;
layout(constant_id = 1) const bool k_subsurface = false;

layout(location = 0) in vec2 inUv;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inWorldPosition;
layout(location = 3) flat in uint inMaterialIndex;

layout(push_constant) uniform PushConstants
{
    mat4 viewProjection;
    layout(offset = 72) Materials materials;
    layout(offset = 80) SceneData scene;
    layout(offset = 104) uint drawOrder;
    uint scatterTexture;
    uint pictureTexture;
    uint surfaceTexture;
    uint nearestTexture;
    float closenessScale;
} pc;

const float k_maxColor = 65000.0;

struct MeshSurface
{
    Surface surface;
    vec3 emissive;
    float opacity;
};

vec4 sampleMaterialTexture(uint index, vec2 uv)
{
    return sampleTiled(index, uv, pc.scene.textureBias);
}

uvec2 findBoxValues()
{
    return pc.scene.boxValues;
}

float findBrightestGlow()
{
    return k_maxColor / pc.scene.exposure;
}

#include "material_inputs.glsl"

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

    MaterialInputs inputs = loadMaterialInputs(material, inUv * material.repeat);
    vec3 geometricNormal = normalize(inNormal);

    if(!gl_FrontFacing)
        geometricNormal = -geometricNormal;

    vec3 n = inputs.hasNormal ? applyNormalMap(geometricNormal, inputs.normal) : geometricNormal;

    Surface surface;
    surface.albedo = inputs.baseColor;
    surface.shinesThrough = k_subsurface;
    surface.subsurface = inputs.subsurface;
    surface.normal = n;
    surface.geometricNormal = geometricNormal;
    surface.position = inWorldPosition;
    surface.roughness = clamp(inputs.roughness, 0.0, 1.0);
    surface.metallic = clamp(inputs.metallic, 0.0, 1.0);
    surface.occlusion = inputs.occlusion;
    surface.openDirection = n;

    return MeshSurface(surface, inputs.emissive, inputs.opacity);
}

#endif
