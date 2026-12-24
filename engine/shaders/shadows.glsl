#ifndef VLX_SHADOWS_GLSL
#define VLX_SHADOWS_GLSL

#include "bindless.glsl"
#include "scene_data.glsl"

const uint k_cascadeCount = 4u;
const float k_cascadeBlend = 0.1;

float viewDepthOf(SceneData scene, vec3 position)
{
    return dot(position - scene.cameraPosition, scene.cameraForward);
}

uint selectCascade(SceneData scene, vec3 position)
{
    float viewDepth = viewDepthOf(scene, position);

    for(uint i = 0u; i < k_cascadeCount; ++i)
    {
        if(viewDepth < scene.cascadeSplits[i])
            return i;
    }

    return k_cascadeCount;
}

float sampleCascade(SceneData scene, uint cascade, vec3 position, vec3 normal)
{
    vec3 offsetPosition = position + normal * scene.normalBias * scene.cascadeTexelSizes[cascade];
    vec4 projected = scene.shadowMatrices[cascade] * vec4(offsetPosition, 1.0);

    if(projected.z >= 1.0)
        return 1.0;

    float cascadeTexel = scene.shadowTexelSize * 2.0;
    float margin = (scene.filterRadius + 1.0) * cascadeTexel;
    vec2 uv = clamp(projected.xy * 0.5 + 0.5, vec2(margin), vec2(1.0 - margin));

    vec2 atlasUv = (uv + vec2(cascade & 1u, cascade >> 1u)) * 0.5;
    float spacing = scene.filterRadius * scene.shadowTexelSize;
    float lit = 0.0;

    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            vec3 coordinate = vec3(atlasUv + vec2(x, y) * spacing, projected.z);
            lit += texture(sampler2DShadow(textures[scene.shadowTexture], compareSamplers[k_samplerDepthCompare]), coordinate);
        }
    }

    return lit / 9.0;
}

float sunShadow(SceneData scene, vec3 position, vec3 normal)
{
    if(scene.shadowTexture == k_noTexture)
        return 1.0;

    uint cascade = selectCascade(scene, position);

    if(cascade >= k_cascadeCount)
        return 1.0;

    float lit = sampleCascade(scene, cascade, position, normal);

    float viewDepth = viewDepthOf(scene, position);
    float splitFar = scene.cascadeSplits[cascade];
    float splitNear = cascade == 0u ? 0.0 : scene.cascadeSplits[cascade - 1u];
    float blend = clamp((splitFar - viewDepth) / ((splitFar - splitNear) * k_cascadeBlend), 0.0, 1.0);

    if(blend < 1.0)
    {
        float next = cascade + 1u < k_cascadeCount ? sampleCascade(scene, cascade + 1u, position, normal) : 1.0;
        lit = mix(next, lit, blend);
    }

    return lit;
}

#endif
