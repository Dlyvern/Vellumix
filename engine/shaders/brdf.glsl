#ifndef VLX_BRDF_GLSL
#define VLX_BRDF_GLSL

#include "constants.glsl"

const float k_leastRoughness = 0.045;
const float k_leastNdotV = 1e-4;

float distributionGgx(float NdotH, float alpha)
{
    float alpha2 = alpha * alpha;
    float d = NdotH * NdotH * (alpha2 - 1.0) + 1.0;
    return alpha2 / (k_pi * d * d);
}

float visibilitySmithGgxCorrelated(float NdotV, float NdotL, float alpha)
{
    float alpha2 = alpha * alpha;
    float ggxV = NdotL * sqrt(NdotV * NdotV * (1.0 - alpha2) + alpha2);
    float ggxL = NdotV * sqrt(NdotL * NdotL * (1.0 - alpha2) + alpha2);
    return 0.5 / max(ggxV + ggxL, 1e-5);
}

float visibleNormalProbability(float NdotV, float NdotH, float alpha)
{
    float alpha2 = alpha * alpha;
    return distributionGgx(NdotH, alpha) * 0.5 / max(NdotV + sqrt(NdotV * NdotV * (1.0 - alpha2) + alpha2), 1e-5);
}

vec3 envBrdfApprox(vec3 f0, float roughness, float NdotV)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

vec3 findMirrorShare(vec3 f0, float roughness, vec3 normal, vec3 view)
{
    return envBrdfApprox(f0, max(roughness, k_leastRoughness), max(dot(normal, view), k_leastNdotV));
}

#endif
