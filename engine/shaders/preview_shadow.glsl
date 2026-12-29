#ifndef VLX_PREVIEW_SHADOW_GLSL
#define VLX_PREVIEW_SHADOW_GLSL

#include "bindless.glsl"
#include "constants.glsl"
#include "scene_data.glsl"

vec2 spreadOverDisk(uint index, uint count, float turn)
{
    const float k_goldenAngle = 2.39996323;

    float angle = (float(index) + turn) * k_goldenAngle + turn * 2.0 * k_pi;
    return vec2(cos(angle), sin(angle)) * sqrt((float(index) + 0.5) / float(count));
}

float previewShadow(SceneData scene, vec3 position)
{
    const uint k_searchCount = 32u;
    const uint k_filterCount = 64u;
    const float k_depthBias = 0.004;
    const float k_widestBlur = 0.35;
    const float k_smallestBlur = 0.003;

    ShadowData shadows = scene.shadows;
    mat4 matrix = shadows.wideSunMatrix;
    vec4 projected = matrix * vec4(position, 1.0);
    vec2 uv = projected.xy * 0.5 + 0.5;

    float uvPerMetre = 0.5 * length(vec3(matrix[0][0], matrix[1][0], matrix[2][0]));
    float depthPerMetre = length(vec3(matrix[0][2], matrix[1][2], matrix[2][2]));
    float depth = projected.z - k_depthBias * depthPerMetre;

    if(depth <= 0.0)
        return 1.0;

    float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float searchRadius = clamp(depth / depthPerMetre * shadows.sunTangent, k_smallestBlur, k_widestBlur) * uvPerMetre;
    float nearest = min(depth, 1.0);
    float blockerDepth = 0.0;
    float blockerCount = 0.0;

    for(uint i = 0u; i < k_searchCount; ++i)
    {
        float stored = textureLod(sampler2D(textures[shadows.wideSunTexture], samplers[k_samplerNearestClamp]), uv + spreadOverDisk(i, k_searchCount, turn) * searchRadius, 0.0).r;

        if(stored < nearest)
        {
            blockerDepth += stored;
            blockerCount += 1.0;
        }
    }

    if(blockerCount == 0.0)
        return 1.0;

    float gap = max(depth - blockerDepth / blockerCount, 0.0) / depthPerMetre;
    float blur = clamp(gap * shadows.sunTangent, k_smallestBlur, k_widestBlur) * uvPerMetre;
    float lit = 0.0;

    for(uint i = 0u; i < k_filterCount; ++i)
    {
        float stored = textureLod(sampler2D(textures[shadows.wideSunTexture], samplers[k_samplerNearestClamp]), uv + spreadOverDisk(i, k_filterCount, turn) * blur, 0.0).r;
        lit += stored < nearest ? 0.0 : 1.0;
    }

    return lit / float(k_filterCount);
}

#endif
