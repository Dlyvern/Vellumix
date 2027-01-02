#ifndef VLX_STATIC_MESH_GLSL
#define VLX_STATIC_MESH_GLSL

#include "bindless.glsl"
#include "ground_steps.glsl"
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
layout(location = 4) flat in uint inObjectFlags;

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

float textureBiasShare = 1.0;

struct MeshSurface
{
    Surface surface;
    vec3 emissive;
    float opacity;
};

vec4 sampleMaterialTexture(uint index, vec2 uv, float repeat)
{
    if(k_ground)
    {
        float pixelSize = exp2(pc.scene.textureBias * textureBiasShare) * repeat;
        return sampleTiled(index, uv, groundStepX * pixelSize, groundStepY * pixelSize);
    }

    return sampleTiled(index, uv, pc.scene.textureBias * textureBiasShare);
}

uvec2 findBoxValues()
{
    return pc.scene.boxValues;
}

float findMaterialTime()
{
    return pc.scene.materialTime;
}

float findBrightestGlow()
{
    return k_maxColor / pc.scene.exposure;
}

float findFacing()
{
    return abs(dot(normalize(inNormal), normalize(pc.scene.cameraPosition - inWorldPosition)));
}

float findUvStep(vec2 uv)
{
    if(k_ground)
        return exp2(pc.scene.textureBias * textureBiasShare) * max(length(groundStepX), length(groundStepY));

    return exp2(pc.scene.textureBias * textureBiasShare) * max(length(dFdx(uv)), length(dFdy(uv)));
}

#include "material_inputs.glsl"
#include "cutout.glsl"
#include "ground.glsl"
#include "normal_map.glsl"

vec3 applyNormalMap(vec3 n, vec3 sampled)
{
    return applyNormalMap(n, sampled, dFdx(inWorldPosition), dFdy(inWorldPosition), dFdx(inUv), dFdy(inUv));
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

bool isHole(MaterialData material)
{
#ifdef VLX_BOXES_CUT_OUT
    const float k_margin = 0.001;
#else
    const float k_margin = 0.0;
#endif

    textureBiasShare = 0.0;
    float value = findHoleValue(material, inUv * material.repeat);
    textureBiasShare = 1.0;

    return value < material.alphaCutoff - k_margin;
}

MeshSurface loadMeshSurface()
{
    MaterialData material = pc.materials.items[inMaterialIndex];

    if(k_ground)
        setGroundSteps(dFdx(inUv) * material.repeat, dFdy(inUv) * material.repeat);

    if(k_alphaMask && isHole(material))
        discard;

    vec3 geometricNormal = normalize(inNormal);

    if(!gl_FrontFacing)
        geometricNormal = -geometricNormal;

    MaterialInputs inputs;
    vec3 n = geometricNormal;

    if(k_ground)
    {
        inputs = loadGroundInputs(pc.materials, inMaterialIndex, pc.scene.ground, inWorldPosition, geometricNormal, inUv);
        n = inputs.normal;
    }
    else
    {
        inputs = loadMaterialInputs(material, inUv * material.repeat);

        if(inputs.hasNormal)
            n = applyNormalMap(geometricNormal, inputs.normal);
    }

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
