#ifndef VLX_BRDF_GLSL
#define VLX_BRDF_GLSL

#include "constants.glsl"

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

#endif
