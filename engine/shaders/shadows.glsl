#ifndef VLX_SHADOWS_GLSL
#define VLX_SHADOWS_GLSL

#include "bindless.glsl"
#include "scene_data.glsl"

const float k_wideSunNormalBias = 2.0;

float viewDepthOf(SceneData scene, vec3 position)
{
    return dot(position - scene.cameraPosition, scene.cameraForward);
}

uint selectCascade(SceneData scene, vec3 position)
{
    float viewDepth = viewDepthOf(scene, position);

    for(uint i = 0u; i < k_cascadeCount; ++i)
    {
        if(viewDepth < scene.shadows.cascadeSplits[i])
            return i;
    }

    return k_cascadeCount;
}

vec3 leaveSurface(SceneData scene, vec3 position, vec3 normal, vec3 toLight)
{
    float surfaceError = scene.shadows.surfaceError * distance(position, scene.cameraPosition);
    return position + toLight * (surfaceError / max(abs(dot(normal, toLight)), k_leastFacing));
}

float filterShadow(uint textureIndex, vec2 uv, float depth, vec2 spacing)
{
    float lit = 0.0;

    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            vec3 coordinate = vec3(uv + vec2(x, y) * spacing, depth);
            lit += textureLod(sampler2DShadow(textures[textureIndex], compareSamplers[k_samplerDepthCompare]), coordinate, 0.0);
        }
    }

    return lit / 9.0;
}

float sampleCascade(SceneData scene, uint cascade, vec3 position, vec3 normal, bool onlyNear)
{
    vec3 offsetPosition = position + normal * scene.shadows.normalBias * scene.shadows.cascadeTexelSizes[cascade];
    vec4 projected = scene.shadows.cascadeMatrices[cascade] * vec4(offsetPosition, 1.0);

    if(projected.z >= 1.0)
        return 1.0;

    float cascadeTexel = scene.shadows.sunTexelSize * 2.0;
    float margin = (scene.shadows.filterRadius + 1.0) * cascadeTexel;
    vec2 uv = clamp(projected.xy * 0.5 + 0.5, vec2(margin), vec2(1.0 - margin));

    vec2 atlasUv = (uv + vec2(cascade & 1u, cascade >> 1u)) * 0.5;

    vec2 spacing = vec2(scene.shadows.filterRadius * scene.shadows.sunTexelSize);
    float lit = filterShadow(scene.shadows.sunTexture, atlasUv, projected.z, spacing);

    if(!onlyNear || lit >= 1.0)
        return lit;

    return 1.0 + lit - filterShadow(scene.shadows.sunTexture, atlasUv, projected.z - scene.shadows.cascadeNearBlockers[cascade], spacing);
}

float sunShadow(SceneData scene, vec3 position, vec3 normal, bool onlyNear)
{
    if(scene.shadows.sunTexture == k_noTexture)
        return 1.0;

    uint cascade = selectCascade(scene, position);

    if(cascade >= k_cascadeCount)
        return 1.0;

    vec3 free = leaveSurface(scene, position, normal, scene.sunDirection);
    float lit = sampleCascade(scene, cascade, free, normal, onlyNear);

    float viewDepth = viewDepthOf(scene, position);
    float splitFar = scene.shadows.cascadeSplits[cascade];
    float splitNear = cascade == 0u ? 0.0 : scene.shadows.cascadeSplits[cascade - 1u];
    float blend = clamp((splitFar - viewDepth) / ((splitFar - splitNear) * k_cascadeBlend), 0.0, 1.0);

    if(blend < 1.0)
    {
        float next = cascade + 1u < k_cascadeCount ? sampleCascade(scene, cascade + 1u, free, normal, onlyNear) : 1.0;
        lit = mix(next, lit, blend);
    }

    return lit;
}

float wideSunShadow(SceneData scene, vec3 position, vec3 normal)
{
    if(scene.shadows.wideSunTexture == k_noTexture)
        return 1.0;

    vec3 offsetPosition = position + normal * (k_wideSunNormalBias * scene.shadows.wideSunTexelSize);
    vec4 projected = scene.shadows.wideSunMatrix * vec4(offsetPosition, 1.0);
    vec2 uv = projected.xy * 0.5 + 0.5;

    if(projected.z >= 1.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))))
        return 1.0;

    vec2 texel = 1.0 / vec2(textureSize(sampler2D(textures[scene.shadows.wideSunTexture], samplers[k_samplerNearestClamp]), 0));

    return filterShadow(scene.shadows.wideSunTexture, uv, projected.z, texel);
}

uint selectCubeFace(vec3 direction)
{
    vec3 size = abs(direction);

    if(size.x >= size.y && size.x >= size.z)
        return direction.x >= 0.0 ? 0u : 1u;

    if(size.y >= size.z)
        return direction.y >= 0.0 ? 2u : 3u;

    return direction.z >= 0.0 ? 4u : 5u;
}

ShadowTile findLocalTile(SceneData scene, Light light, vec3 position)
{
    uint index = light.shadowTile;

    if(light.shadowTileCount > 1u)
        index += selectCubeFace(position - light.position);

    return scene.shadows.localTiles.items[index];
}

float localShadow(SceneData scene, Light light, vec3 position, vec3 normal)
{
    if(light.shadowTileCount == 0u)
        return 1.0;

    ShadowTile tile = findLocalTile(scene, light, position);

    float lightDepth = (tile.matrix * vec4(position, 1.0)).w;
    vec3 offsetPosition = position + normal * (scene.shadows.normalBias * tile.texelPerMetre * lightDepth);
    vec4 projected = tile.matrix * vec4(offsetPosition, 1.0);

    if(projected.w <= 0.0)
        return 1.0;

    vec3 coordinate = projected.xyz / projected.w;
    float margin = (scene.shadows.filterRadius + 1.0) * scene.shadows.localTexelSize;
    vec2 uv = clamp(coordinate.xy * 0.5 + 0.5, vec2(margin), vec2(1.0 - margin));
    vec2 atlasUv = tile.atlasOffset + uv * scene.shadows.localTileScale;
    vec2 spacing = scene.shadows.filterRadius * scene.shadows.localTexelSize * scene.shadows.localTileScale;

    return filterShadow(scene.shadows.localTexture, atlasUv, coordinate.z, spacing);
}

#endif
