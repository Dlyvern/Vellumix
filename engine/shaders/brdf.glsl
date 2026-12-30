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

float firstBounceShare(float alpha, float NdotV)
{
    float alpha2 = alpha * alpha;
    float slope = NdotV / sqrt(NdotV * NdotV * (1.0 - alpha2) + alpha2);
    vec4 low = vec4(1.0, alpha, alpha2, slope);
    vec4 high = slope * vec4(alpha, alpha2, slope, slope * alpha);
    float share = dot(low, vec4(1.0243, -1.1825, 0.40688, -0.59671)) + dot(high, vec4(1.0143, -0.42376, -0.25368, 0.15324));
    float divisor = dot(low, vec4(1.0, -1.0793, 0.33386, -0.29579)) + dot(high.xz, vec2(1.0379, -0.52965));

    return min(share / divisor, 1.0);
}

float edgeShare(float alpha, float NdotV)
{
    float alpha2 = alpha * alpha;
    vec4 low = vec4(1.0, alpha, alpha2, NdotV);
    vec4 high = NdotV * vec4(alpha, alpha2, NdotV, NdotV * alpha);
    float divisor = dot(low, vec4(1.0, 13.786, 8.3339, -0.28601)) + dot(high, vec4(-41.59, 132.25, 11.821, -16.28));

    return 0.94225 * pow(1.0 - NdotV, 3.0) / divisor;
}

vec3 bounceGain(vec3 f0, float firstBounce)
{
    return 1.0 + f0 * (1.0 / firstBounce - 1.0);
}

vec3 findMirrorShare(vec3 f0, float roughness, vec3 normal, vec3 view)
{
    float limited = max(roughness, k_leastRoughness);
    float alpha = limited * limited;
    float NdotV = clamp(dot(normal, view), k_leastNdotV, 1.0);
    float firstBounce = firstBounceShare(alpha, NdotV);
    float edge = min(edgeShare(alpha, NdotV), firstBounce);

    return min((f0 * (firstBounce - edge) + edge) * bounceGain(f0, firstBounce), vec3(1.0));
}

#endif
