#version 460

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#extension GL_GOOGLE_include_directive : require

#include "decal_data.glsl"
#include "tiled_texture.glsl"

layout(location = 0) flat in uint inDecal;

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outSlope;
layout(location = 2) out vec4 outRoughness;
layout(location = 3) out vec4 outGlow;

const float k_maxColor = 65000.0;

vec2 uvStepX = vec2(0.0);
vec2 uvStepY = vec2(0.0);
float facingHere = 1.0;

vec4 sampleMaterialTexture(uint index, vec2 uv, float repeat)
{
    float pixelSize = exp2(pc.view.textureBias) * repeat;
    return sampleTiled(index, uv, uvStepX * pixelSize, uvStepY * pixelSize);
}

uvec2 findBoxValues()
{
    return pc.view.boxValues;
}

float findMaterialTime()
{
    return pc.view.materialTime;
}

float findBrightestGlow()
{
    return k_maxColor / pc.view.exposure;
}

float findFacing()
{
    return facingHere;
}

float findUvStep(vec2 uv)
{
    return exp2(pc.view.textureBias) * max(length(uvStepX), length(uvStepY));
}

#include "decal_layers.glsl"

float loadDepth(vec2 pixel)
{
    const float k_outside = 1.0e10;

    if(any(lessThan(pixel, vec2(0.0))) || any(greaterThan(pixel, pc.view.size)))
        return k_outside;

    return texelFetch(sampler2D(textures[pc.view.depthTexture], samplers[k_samplerNearestClamp]), ivec2(pixel), 0).r;
}

vec3 findPlace(vec2 pixel, float depth)
{
    vec4 world = pc.view.clipToWorld * vec4(pixel / pc.view.size * 2.0 - 1.0, depth, 1.0);
    return world.xyz / world.w;
}

vec3 findStep(vec2 direction, float depth, vec3 place)
{
    vec2 pixel = gl_FragCoord.xy;
    float before = loadDepth(pixel - direction);
    float after = loadDepth(pixel + direction);
    float bendBefore = abs(2.0 * before - loadDepth(pixel - 2.0 * direction) - depth);
    float bendAfter = abs(2.0 * after - loadDepth(pixel + 2.0 * direction) - depth);

    if(bendBefore < bendAfter)
        return place - findPlace(pixel - direction, before);

    return findPlace(pixel + direction, after) - place;
}

float findShare(Decal decal, vec3 placeInBox, vec3 surfaceNormal)
{
    const float k_hardEnd = 1.0e-5;

    float turned = clamp(dot(surfaceNormal, decal.facing) * decal.angleFade.x + decal.angleFade.y, 0.0, 1.0);
    float end = clamp((0.5 - abs(placeInBox.z)) / max(0.5 * decal.softEnds, k_hardEnd), 0.0, 1.0);

    return decal.strength * turned * end;
}

void main()
{
    Decal decal = pc.view.decals.items[inDecal];
    MaterialData material = pc.view.materials.items[decal.materialIndex];

    float depth = loadDepth(gl_FragCoord.xy);
    vec3 place = findPlace(gl_FragCoord.xy, depth);
    vec3 placeInBox = (decal.worldToBox * vec4(place, 1.0)).xyz;

    if(any(greaterThan(abs(placeInBox), vec3(0.5))))
        discard;

    vec3 stepX = findStep(vec2(1.0, 0.0), depth, place);
    vec3 stepY = findStep(vec2(0.0, 1.0), depth, place);
    vec3 normal = normalize(cross(stepY, stepX));
    float share = findShare(decal, placeInBox, normal);

    if(!(share > 0.0))
        discard;

    mat3 turnToBox = mat3(decal.worldToBox);
    vec2 uvPerBox = vec2(1.0, -1.0) * material.repeat;
    uvStepX = (turnToBox * stepX).xy * uvPerBox;
    uvStepY = (turnToBox * stepY).xy * uvPerBox;
    facingHere = abs(dot(normal, normalize(findPlace(gl_FragCoord.xy, 0.0) - place)));

    MaterialInputs inputs = loadMaterialInputs(material, vec2(placeInBox.x + 0.5, 0.5 - placeInBox.y) * material.repeat);
    share *= clamp(inputs.alpha * inputs.opacity, 0.0, 1.0);

    if(share <= 0.0)
        discard;

    DecalLayers layers = makeDecalLayers(material, inputs, decal.right, decal.up, share);
    outColor = layers.color;
    outSlope = layers.slope;
    outRoughness = layers.roughness;
    outGlow = vec4(min(layers.glow.rgb * pc.view.exposure, vec3(k_maxColor)), layers.glow.a);
}
